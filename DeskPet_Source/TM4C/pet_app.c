#include "pet_app.h"

enum {
    MAX_ATTRIBUTE = 100,
    COOLDOWN_MS = 3000,
    HAPPY_MS = 1200,
    EAR_FRAME_MS = 150,
    EAR_BOUNCE_FRAMES = 4,
    NOTICE_MS = 1000,
    BLINK_EVERY_MS = 3000,
    BLINK_MS = 120,
    GAME_COST = 10,
    GAME_RELEASE_MS = 20,
    GAME_WAIT_MIN_MS = 1000,
    GAME_WAIT_RANGE_MS = 1501,
    GAME_RESPONSE_MS = 3000,
    GAME_FEEDBACK_MS = 800,
    CATCH_STEP_MS = 260,
    CATCH_SPEEDUP_MS = 13,
    SNAKE_START_DELAY_MS = 900,
    SNAKE_STEP_MS = 410,
    SNAKE_SPEEDUP_MS = 12
};

typedef enum {
    SNAKE_UP, SNAKE_RIGHT, SNAKE_DOWN, SNAKE_LEFT, SNAKE_DIRECTIONS
} SnakeDirection;

static PetView view;
static uint32_t fullness_at, energy_at, mood_at, model_at;
static uint32_t feed_at, touch_at, happy_at, notice_at, blink_at;
static bool fed, petted, happy;
static uint32_t home_key_at;
static bool home_key_seen;
static uint32_t random_state;
static bool random_seeded;
static uint32_t phase_at, wait_ms, release_at, reaction_sum;
static bool release_observed;
static uint32_t catch_step_at;
static uint32_t snake_step_at, snake_step_ms;
static SnakeDirection snake_direction, snake_next_direction;

static uint32_t NextRandom(void)
{
    random_state = random_state * 1664525u + 1013904223u;
    return random_state >> 16;
}

static uint8_t AddAttribute(uint8_t value, uint32_t amount)
{
    uint32_t total = (uint32_t)value + amount;
    return (uint8_t)(total > MAX_ATTRIBUTE ? MAX_ATTRIBUTE : total);
}

static uint8_t SubtractAttribute(uint8_t value, uint32_t amount)
{
    return amount >= value ? 0u : (uint8_t)(value - amount);
}

static void AwardGameSnacks(uint8_t reward)
{
    unsigned snacks = view.snacks + reward;
    view.snacks = (uint8_t)(snacks > PET_MAX_SNACKS ? PET_MAX_SNACKS : snacks);
    view.mood = AddAttribute(view.mood, 5u);
    Board_Beep();
}

static uint32_t PeriodsElapsed(uint32_t now, uint32_t *since, uint32_t period)
{
    uint32_t steps = (now - *since) / period;
    *since += steps * period;
    return steps;
}

static void ResetAttributeTimers(uint32_t now)
{
    fullness_at = now;
    energy_at = now;
    mood_at = now;
    model_at = now;
}

static uint32_t CurrentModelTime(uint32_t now)
{
    /* An interrupt can enqueue an event just before the previous main-loop
       clock snapshot. Its timestamp must not move attribute time backward. */
    return now - model_at > UINT32_MAX / 2u ? model_at : now;
}

static void ResetPet(uint32_t now)
{
    view.fullness = view.demo ? 25u : 60u;
    view.energy = view.demo ? 35u : 60u;
    view.mood = view.demo ? 40u : 60u;
    view.menu = MENU_FEED;
    view.face = view.demo ? FACE_HUNGRY : FACE_IDLE;
    view.ear_pose = EARS_REST;
    view.blink = false;
    view.notice = NOTICE_NONE;
    fed = false;
    petted = false;
    happy = false;
    blink_at = now - BLINK_MS;
    ResetAttributeTimers(now);
}

static void SetMode(PetMode mode, uint32_t now)
{
    view.mode = mode;
    view.ear_pose = EARS_REST;
    view.notice = NOTICE_NONE;
    view.blink = false;
    if (mode == PET_HOME || mode == PET_SLEEP) {
        ResetAttributeTimers(now);
        blink_at = now - BLINK_MS;
        home_key_seen = false;
    }
    Board_FlushInputs();
}

static void ShowNotice(PetNotice notice, uint32_t now)
{
    view.notice = notice;
    notice_at = now;
}

static void StartHappy(uint32_t now)
{
    happy_at = now;
    happy = true;
}

static void Feed(uint32_t now)
{
    bool used_snack;
    if (fed && now - feed_at < COOLDOWN_MS) {
        ShowNotice(NOTICE_WAIT, now);
        return;
    }

    used_snack = view.snacks != 0u;
    if (used_snack) {
        --view.snacks;
        view.mood = AddAttribute(view.mood, 8u);
        ShowNotice(NOTICE_SNACK_FED, now);
    } else {
        view.notice = NOTICE_NONE;
    }
    view.fullness = AddAttribute(view.fullness, used_snack ? 25u : 20u);
    fed = true;
    feed_at = now;
    StartHappy(now);
    Board_Beep();
}

static void Touch(uint32_t now)
{
    if (petted && now - touch_at < COOLDOWN_MS) {
        ShowNotice(NOTICE_WAIT, now);
        return;
    }

    view.mood = AddAttribute(view.mood, 10u);
    petted = true;
    touch_at = now;
    view.ear_pose = EARS_UP;
    view.notice = NOTICE_NONE;
    StartHappy(now);
}

static void PrepareRound(void)
{
    view.phase = GAME_READY;
    view.notice = NOTICE_NONE;
    view.reaction_ms = 0u;
    release_observed = false;
}

static void StartGame(uint32_t now)
{
    if (view.energy < GAME_COST) {
        ShowNotice(NOTICE_LOW_ENERGY, now);
        return;
    }

    SetMode(PET_GAME, now);
    Board_SetGameLed(false);
    view.round = 1u;
    view.valid_count = 0u;
    view.average_ms = 0u;
    reaction_sum = 0u;
    happy = false;
    PrepareRound();
}

static void FinishRound(PetNotice notice, uint32_t reaction, uint32_t now)
{
    Board_SetGameLed(false);
    view.phase = GAME_FEEDBACK;
    view.notice = notice;
    view.reaction_ms = reaction;
    phase_at = now;
    if (notice == NOTICE_REACTION) {
        ++view.valid_count;
        reaction_sum += reaction;
    }
}

static void FinishGame(uint32_t now)
{
    view.energy = SubtractAttribute(view.energy, GAME_COST);
    if (view.valid_count != 0u) {
        view.average_ms = reaction_sum / view.valid_count;
        view.mood = AddAttribute(view.mood, 5u);
    }
    SetMode(PET_RESULT, now);
    Board_Beep();
}

static void GameInput(InputEvent event)
{
    if (event.kind == SW1_PRESS || event.kind == BUTTON_UP) {
        Board_SetGameLed(false);
        SetMode(PET_HOME, event.at_ms);
        return;
    }
    if (event.kind != SW2_PRESS) {
        return;
    }

    if (view.phase == GAME_WAIT) {
        FinishRound(NOTICE_EARLY, 0u, Board_NowMs());
    } else if (view.phase == GAME_GO) {
        uint32_t reaction = event.at_ms - phase_at;
        if (reaction <= GAME_RESPONSE_MS) {
            FinishRound(NOTICE_REACTION, reaction, Board_NowMs());
        } else if (reaction > UINT32_MAX / 2u) {
            FinishRound(NOTICE_EARLY, 0u, Board_NowMs());
        } else {
            FinishRound(NOTICE_TIMEOUT, 0u, Board_NowMs());
        }
    }
}

static void UpdateGame(uint32_t now, bool keys_released)
{
    switch (view.phase) {
    case GAME_READY:
        if (!keys_released) {
            release_observed = false;
        } else if (!release_observed) {
            release_at = now;
            release_observed = true;
        } else if (now - release_at >= GAME_RELEASE_MS) {
            wait_ms = GAME_WAIT_MIN_MS + (NextRandom() % GAME_WAIT_RANGE_MS);
            phase_at = now;
            view.phase = GAME_WAIT;
        }
        break;
    case GAME_WAIT:
        if (now - phase_at >= wait_ms) {
            Board_SetGameLed(true);
            phase_at = Board_NowMs();
            view.phase = GAME_GO;
        }
        break;
    case GAME_GO:
        if (now - phase_at > GAME_RESPONSE_MS) {
            FinishRound(NOTICE_TIMEOUT, 0u, now);
        }
        break;
    case GAME_FEEDBACK:
        if (now - phase_at >= GAME_FEEDBACK_MS) {
            if (view.round == GAME_ROUNDS) {
                FinishGame(now);
            } else {
                ++view.round;
                PrepareRound();
            }
        }
        break;
    }
}

static void SpawnCatchItem(void)
{
    view.catch_lane = (uint8_t)(NextRandom() % CATCH_LANES);
    view.catch_rock = NextRandom() % 5u == 0u;
    view.catch_row = 0u;
}

static void StartCatch(uint32_t now)
{
    if (view.energy < GAME_COST) {
        ShowNotice(NOTICE_LOW_ENERGY, now);
        return;
    }

    SetMode(PET_CATCH, now);
    view.catch_score = 0u;
    view.catch_misses = 0u;
    view.catch_player = CATCH_LANES / 2u;
    SpawnCatchItem();
    view.catch_rock = false;
    catch_step_at = now;
}

static void UpdateCatch(uint32_t now)
{
    const uint32_t period = CATCH_STEP_MS - view.catch_score * CATCH_SPEEDUP_MS;
    bool caught;

    if (now - catch_step_at < period) {
        return;
    }
    catch_step_at = now;
    if (++view.catch_row < CATCH_ROWS) {
        return;
    }

    caught = view.catch_lane == view.catch_player;
    if (caught && !view.catch_rock) {
        ++view.catch_score;
    } else if (caught || !view.catch_rock) {
        ++view.catch_misses;
    }

    if (view.catch_score == CATCH_GOAL || view.catch_misses == CATCH_MAX_MISSES) {
        view.energy = SubtractAttribute(view.energy, GAME_COST);
        if (view.catch_score == CATCH_GOAL) {
            AwardGameSnacks(CATCH_REWARD);
        }
        SetMode(PET_CATCH_RESULT, now);
        return;
    }
    SpawnCatchItem();
}

static bool SnakeOccupies(int x, int y, unsigned length)
{
    unsigned i;
    for (i = 0; i < length; ++i) {
        if (view.snake_x[i] == x && view.snake_y[i] == y) {
            return true;
        }
    }
    return false;
}

static void SpawnSnakeFood(void)
{
    const unsigned cells = SNAKE_COLS * SNAKE_ROWS;
    unsigned remaining = NextRandom() % (cells - view.snake_length);
    unsigned cell;

    for (cell = 0; cell < cells; ++cell) {
        int x = (int)(cell % SNAKE_COLS);
        int y = (int)(cell / SNAKE_COLS);
        if (!SnakeOccupies(x, y, view.snake_length)) {
            if (remaining == 0u) {
                view.snake_food_x = (uint8_t)x;
                view.snake_food_y = (uint8_t)y;
                return;
            }
            --remaining;
        }
    }
}

static void StartSnake(uint32_t now)
{
    unsigned i;
    if (view.energy < GAME_COST) {
        ShowNotice(NOTICE_LOW_ENERGY, now);
        return;
    }

    SetMode(PET_SNAKE, now);
    view.snake_length = SNAKE_START_LENGTH;
    view.snake_score = 0u;
    for (i = 0; i < SNAKE_START_LENGTH; ++i) {
        view.snake_x[i] = (uint8_t)(SNAKE_COLS / 2u - i);
        view.snake_y[i] = SNAKE_ROWS / 2u;
    }
    snake_direction = SNAKE_RIGHT;
    snake_next_direction = snake_direction;
    snake_step_at = now;
    snake_step_ms = SNAKE_START_DELAY_MS;
    SpawnSnakeFood();
}

static void SnakeInput(InputEvent event)
{
    SnakeDirection requested;
    switch (event.kind) {
    case BUTTON_UP: requested = SNAKE_UP; break;
    case BUTTON_RIGHT: requested = SNAKE_RIGHT; break;
    case BUTTON_DOWN: requested = SNAKE_DOWN; break;
    case BUTTON_LEFT: requested = SNAKE_LEFT; break;
    case SW2_PRESS:
        SetMode(PET_HOME, event.at_ms);
        return;
    default:
        return;
    }

    if (snake_next_direction == snake_direction &&
        requested != (snake_direction + 2u) % SNAKE_DIRECTIONS) {
        snake_next_direction = requested;
    }
}

static void FinishSnake(uint32_t now)
{
    view.energy = SubtractAttribute(view.energy, GAME_COST);
    if (view.snake_score == SNAKE_GOAL) {
        AwardGameSnacks(SNAKE_REWARD);
    }
    SetMode(PET_SNAKE_RESULT, now);
}

static void UpdateSnake(uint32_t now)
{
    static const int8_t dx[SNAKE_DIRECTIONS] = {0, 1, 0, -1};
    static const int8_t dy[SNAKE_DIRECTIONS] = {-1, 0, 1, 0};
    unsigned i;
    int x, y;
    bool growing;

    if (now - snake_step_at < snake_step_ms) {
        return;
    }
    snake_step_at = now;
    snake_direction = snake_next_direction;
    x = (int)view.snake_x[0] + dx[snake_direction];
    y = (int)view.snake_y[0] + dy[snake_direction];
    growing = x == view.snake_food_x && y == view.snake_food_y;
    /* The last body cell is vacated this step unless the pet grows. */
    if (x < 0 || x >= SNAKE_COLS || y < 0 || y >= SNAKE_ROWS ||
        SnakeOccupies(x, y, view.snake_length - (growing ? 0u : 1u))) {
        FinishSnake(now);
        return;
    }

    if (growing) {
        ++view.snake_length;
        ++view.snake_score;
    }
    for (i = view.snake_length - 1u; i > 0u; --i) {
        view.snake_x[i] = view.snake_x[i - 1u];
        view.snake_y[i] = view.snake_y[i - 1u];
    }
    view.snake_x[0] = (uint8_t)x;
    view.snake_y[0] = (uint8_t)y;
    snake_step_ms = SNAKE_STEP_MS - view.snake_score * SNAKE_SPEEDUP_MS;

    if (view.snake_score == SNAKE_GOAL) {
        FinishSnake(now);
    } else if (growing) {
        SpawnSnakeFood();
    }
}

static void UpdatePet(uint32_t now)
{
    bool asleep = view.mode == PET_SLEEP;
    uint32_t level_period = view.demo ? 10000u : 60000u;
    uint32_t steps = PeriodsElapsed(now, &fullness_at, level_period);
    model_at = now;
    view.fullness = SubtractAttribute(view.fullness, steps);
    if (asleep) {
        steps = PeriodsElapsed(now, &energy_at, view.demo ? 500u : 5000u);
        view.energy = AddAttribute(view.energy, steps * 2u);
    } else {
        steps = PeriodsElapsed(now, &energy_at, level_period);
        view.energy = SubtractAttribute(view.energy, steps);
        steps = PeriodsElapsed(now, &mood_at, view.demo ? 20000u : 120000u);
        view.mood = SubtractAttribute(view.mood, steps);
    }

    if (view.notice != NOTICE_NONE && now - notice_at >= NOTICE_MS) {
        view.notice = NOTICE_NONE;
    }
    if (happy && now - happy_at >= HAPPY_MS) {
        happy = false;
    }
    if (view.ear_pose != EARS_REST) {
        uint32_t frame = (now - touch_at) / EAR_FRAME_MS;
        if (frame >= EAR_BOUNCE_FRAMES) {
            view.ear_pose = EARS_REST;
        } else {
            view.ear_pose = frame % 2u == 0u ? EARS_UP : EARS_DOWN;
        }
    }

    if (asleep) {
        view.face = FACE_SLEEP;
    } else if (happy) {
        view.face = FACE_HAPPY;
    } else if (view.energy < 20u) {
        view.face = FACE_TIRED;
    } else if (view.fullness < 30u) {
        view.face = FACE_HUNGRY;
    } else {
        view.face = FACE_IDLE;
    }

    if (now - blink_at >= BLINK_EVERY_MS) {
        blink_at += ((now - blink_at) / BLINK_EVERY_MS) * BLINK_EVERY_MS;
    }
    view.blink = view.face == FACE_IDLE && now - blink_at < BLINK_MS;
}

void PetApp_Init(uint32_t now)
{
    const PetView initial = { .mode = PET_HOME };
    view = initial;
    random_seeded = false;
    home_key_seen = false;
    Board_SetGameLed(false);
    ResetPet(now);
}

void PetApp_Handle(InputEvent event)
{
    uint32_t now = event.at_ms;
    if (!random_seeded) {
        random_state = now ^ 0x9e3779b9u;
        random_seeded = true;
    }

    if (view.mode == PET_GAME) {
        GameInput(event);
        return;
    }
    if (view.mode == PET_CATCH) {
        if (event.kind == SW1_LONG || event.kind == BUTTON_UP) {
            SetMode(PET_HOME, now);
        } else if ((event.kind == SW1_PRESS || event.kind == BUTTON_LEFT) &&
                   view.catch_player > 0u) {
            --view.catch_player;
        } else if ((event.kind == SW2_PRESS || event.kind == BUTTON_RIGHT) &&
                   view.catch_player + 1u < CATCH_LANES) {
            ++view.catch_player;
        }
        return;
    }
    if (view.mode == PET_CATCH_RESULT) {
        if (event.kind == SW2_SHORT) {
            view.menu = MENU_FEED;
            SetMode(PET_HOME, now);
            if (view.catch_score == CATCH_GOAL) {
                StartHappy(now);
            }
        }
        return;
    }
    if (view.mode == PET_SNAKE) {
        SnakeInput(event);
        return;
    }
    if (view.mode == PET_SNAKE_RESULT) {
        if (event.kind == SW2_SHORT) {
            view.menu = MENU_FEED;
            SetMode(PET_HOME, now);
            if (view.snake_score == SNAKE_GOAL) {
                StartHappy(now);
            }
        }
        return;
    }
    if (view.mode == PET_RESULT) {
        if (event.kind == SW2_SHORT) {
            SetMode(PET_HOME, now);
            if (view.valid_count != 0u) {
                StartHappy(now);
            }
        }
        return;
    }

    now = CurrentModelTime(now);
    UpdatePet(now);
    if (view.mode == PET_SLEEP) {
        if (event.kind == SW2_SHORT || event.kind == TOUCH_PRESS) {
            SetMode(PET_HOME, now);
        }
        return;
    }

    if (event.kind == SW1_SHORT || event.kind == SW1_LONG || event.kind == SW2_SHORT ||
        event.kind == BUTTON_UP || event.kind == BUTTON_DOWN ||
        event.kind == BUTTON_LEFT || event.kind == BUTTON_RIGHT) {
        home_key_seen = true;
        home_key_at = event.at_ms;
    }

    switch (event.kind) {
    case BUTTON_UP:
    case BUTTON_LEFT:
        view.menu = (PetMenu)((view.menu + MENU_COUNT - 1u) % MENU_COUNT);
        view.notice = NOTICE_NONE;
        break;
    case BUTTON_DOWN:
    case BUTTON_RIGHT:
    case SW1_SHORT:
        view.menu = (PetMenu)((view.menu + 1u) % MENU_COUNT);
        view.notice = NOTICE_NONE;
        break;
    case SW1_LONG:
        view.demo = !view.demo;
        ResetPet(now);
        Board_FlushInputs();
        break;
    case SW2_SHORT:
        switch (view.menu) {
        case MENU_FEED:
            Feed(now);
            break;
        case MENU_SLEEP:
            happy = false;
            SetMode(PET_SLEEP, now);
            break;
        case MENU_BOOST:
            view.energy = MAX_ATTRIBUTE;
            energy_at = now;
            ShowNotice(NOTICE_ENERGY_FULL, now);
            break;
        case MENU_PLAY:
            StartGame(now);
            break;
        case MENU_CATCH:
            StartCatch(now);
            break;
        case MENU_SNAKE:
            StartSnake(now);
            break;
        case MENU_COUNT:
            break;
        }
        break;
    case TOUCH_PRESS:
        if (!home_key_seen || home_key_at != event.at_ms) {
            Touch(now);
        }
        break;
    default:
        break;
    }
}

void PetApp_Update(uint32_t now, bool keys_released)
{
    if (view.mode == PET_GAME) {
        UpdateGame(now, keys_released);
    } else if (view.mode == PET_CATCH) {
        UpdateCatch(now);
    } else if (view.mode == PET_SNAKE) {
        UpdateSnake(now);
    } else if (view.mode != PET_RESULT && view.mode != PET_CATCH_RESULT &&
               view.mode != PET_SNAKE_RESULT) {
        UpdatePet(CurrentModelTime(now));
    }
}

const PetView *PetApp_View(void)
{
    return &view;
}
