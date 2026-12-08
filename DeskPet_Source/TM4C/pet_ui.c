#include <stdbool.h>
#include <stdint.h>

#include "ST7735.h"
#include "pet_ui.h"

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xf8u) << 8) | (((g) & 0xfcu) << 3) | ((b) >> 3)))

static const uint16_t background = RGB565(13, 24, 39);
static const uint16_t panel = RGB565(28, 45, 64);
static const uint16_t track = RGB565(48, 70, 91);
static const uint16_t ink = RGB565(244, 245, 236);
static const uint16_t muted = RGB565(164, 185, 202);
static const uint16_t mint = RGB565(117, 235, 185);
static const uint16_t amber = RGB565(255, 206, 113);
static const uint16_t coral = RGB565(255, 132, 141);
static const uint16_t face_ink = RGB565(49, 40, 44);

#define PET_FUR RGB565(252, 253, 251)
#define PET_EYE RGB565(68, 139, 187)
#define PET_CHEEK RGB565(253, 193, 207)

static const uint8_t letters[26][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
};

static const uint8_t digits[10][7] = {
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14}
};

static bool has_frame;
static PetView previous;

static void rounded_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    ST7735_FillRect(x + 2, y, w - 4, h, color);
    ST7735_FillRect(x, y + 2, 2, h - 4, color);
    ST7735_FillRect(x + w - 2, y + 2, 2, h - 4, color);
}

static const uint8_t *glyph(char c)
{
    static const uint8_t slash[7] = {1,1,2,4,8,16,16};
    static const uint8_t exclamation[7] = {4,4,4,4,4,0,4};
    if (c >= 'A' && c <= 'Z') {
        return letters[c - 'A'];
    }
    if (c >= '0' && c <= '9') {
        return digits[c - '0'];
    }
    if (c == '/') {
        return slash;
    }
    if (c == '!') {
        return exclamation;
    }
    return 0;
}

static void text_at(int16_t x, int16_t y, const char *text, int16_t scale, uint16_t color)
{
    while (*text != '\0') {
        const uint8_t *bitmap = glyph(*text++);
        int16_t row;
        if (bitmap != 0) {
            for (row = 0; row < 7; ++row) {
                int16_t col = 0;
                while (col < 5) {
                    int16_t first = col;
                    while (col < 5 && (bitmap[row] & (16u >> col)) != 0u) {
                        ++col;
                    }
                    if (first < col) {
                        ST7735_FillRect(x + first * scale, y + row * scale,
                                        (col - first) * scale, scale, color);
                    } else {
                        ++col;
                    }
                }
            }
        }
        x += 6 * scale;
    }
}

static void centered(int16_t y, const char *text, int16_t scale, uint16_t color)
{
    const char *end = text;
    int16_t width;
    while (*end != '\0') {
        ++end;
    }
    width = (int16_t)((end - text) * 6 * scale - scale);
    text_at((ST7735_WIDTH - width) / 2, y, text, scale, color);
}

static char *decimal(char *out, uint32_t value)
{
    char reversed[10];
    unsigned count = 0;
    do {
        reversed[count++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (count > 0u) {
        *out++ = reversed[--count];
    }
    *out = '\0';
    return out;
}

static void milliseconds(char *out, uint32_t value)
{
    if (value > 9999u) {
        value = 9999u;
    }
    out = decimal(out, value);
    *out++ = ' ';
    *out++ = 'M';
    *out++ = 'S';
    *out = '\0';
}

static void draw_header(const PetView *view)
{
    char snacks[] = "S00";
    bool demo = view->demo;
    snacks[1] = (char)('0' + view->snacks / 10u);
    snacks[2] = (char)('0' + view->snacks % 10u);
    ST7735_FillRect(0, 0, ST7735_WIDTH, 19, background);
    ST7735_FillRect(6, 7, 4, 7, mint);
    text_at(14, 7, "DESK PET", 1, ink);
    text_at(68, 7, snacks, 1, amber);
    rounded_rect(92, 4, 30, 13, demo ? amber : panel);
    text_at(96, 7, demo ? "DEMO" : "NORM", 1, demo ? background : muted);
    ST7735_FillRect(6, 18, 116, 1, track);
}

static void draw_sprite(int16_t x, int16_t y, int16_t scale,
                        const char *const *rows, unsigned height)
{
    /* 1: outline, 2: fur, 3: shade, 4: eyes, 5: cheeks. Space is transparent. */
    static const uint16_t colors[] = {
        RGB565(46, 99, 140), PET_FUR, RGB565(201, 229, 247), PET_EYE, PET_CHEEK
    };
    unsigned row;

    for (row = 0; row < height; ++row) {
        const char *pixels = rows[row];
        int16_t first = 0;
        while (pixels[first] != '\0') {
            char shade = pixels[first];
            int16_t end = first + 1;
            while (pixels[end] == shade) {
                ++end;
            }
            if (shade != ' ') {
                ST7735_FillRect(x + first * scale, y + (int16_t)row * scale,
                                (end - first) * scale, scale, colors[shade - '1']);
            }
            first = end;
        }
    }
}

static void draw_pet_body(void)
{
    static const char *const body[] = {
        "             12221111112221             ",
        "           11222212222122221            ",
        "         112212211222211221             ",
        "         122211122222222111             ",
        "        12211122222222222211            ",
        "         1311222222222222221            ",
        "         1131222222222222221            ",
        "           11333313333133331            ",
        "            11331 1111 13311            ",
        "              11        11              ",
    };
    rounded_rect(6, 23, 116, 66, panel);
    draw_sprite(24, 55, 2, body, sizeof(body) / sizeof(body[0]));
}

static void draw_pet_head(PetEarPose pose)
{
    static const char *const heads[][14] = {
        [EARS_REST] = {
            "                                        ",
            "                                        ",
            "               1111111111               ",
            "            1112222222222111            ",
            "          11122222222222222111          ",
            "          112222222222222222121  1111   ",
            "         11222222222222222222121122221  ",
            "   1111 121222222222222222222122222221  ",
            "  122221221222222222222222222122222221  ",
            "  122222221222222222222222222122222221  ",
            "  12222222122222222222222222212222221   ",
            "  1333333312222222222222222221113111    ",
            "   13333311122222222222222221   1       ",
            "    11111   1111122222211111            ",
        },
        [EARS_UP] = {
            "                                        ",
            "                                  111   ",
            "               1111111111        122211 ",
            "   1111     1112222222222111    1222221 ",
            "  122221  11122222222222222111  1222221 ",
            " 12222221 11222222222222222212112222221 ",
            " 12222222112222222222222222221222222221 ",
            " 1222222221222222222222222222122222221  ",
            "  12222222122222222222222222212222221   ",
            "   122222212222222222222222221222221    ",
            "   11222221222222222222222222111111     ",
            "     1133112222222222222222221          ",
            "       11  122222222222222221           ",
            "            1112222222222111            ",
        },
        [EARS_DOWN] = {
            "                                        ",
            "                                        ",
            "               1111111111               ",
            "            1112222222222111            ",
            "          11122222222222222111          ",
            "         1212222222222222222121         ",
            "        121222222222222222222121        ",
            "     1 122122222222222222222212211111   ",
            "   11212221222222222222222222122222221  ",
            "  1222222212222222222222222221222222221 ",
            "  1222222212222222222222222221222222221 ",
            "  1333333312222222222222222221133333331 ",
            "  13333311 122222222222222221  1133331  ",
            "   11111    1112222222222111     1111   ",
        },
    };
    static const char *const heart[] = {
        "55 55",
        "55555",
        "55555",
        " 555 ",
        "  5  ",
    };

    ST7735_FillRect(24, 27, 94, 28, panel);
    draw_sprite(24, 27, 2, heads[pose], sizeof(heads[0]) / sizeof(heads[0][0]));
    if (pose != EARS_REST) {
        draw_sprite(107, pose == EARS_UP ? 30 : 34, 2,
                    heart, sizeof(heart) / sizeof(heart[0]));
    }
}

static void draw_pet_head_icon(int16_t x, int16_t y)
{
    static const char *const head[] = {
        "   1111   ",
        "  122221  ",
        " 11222211 ",
        "1212222121",
        "1224224221",
        " 11522511 ",
        "   1111   "
    };
    draw_sprite(x, y, 1, head, sizeof(head) / sizeof(head[0]));
}

static void draw_eye(int16_t x, PetFace face, bool blink)
{
    if (face == FACE_HAPPY) {
        ST7735_FillRect(x + 1, 44, 3, 1, PET_EYE);
        ST7735_FillRect(x, 45, 1, 2, PET_EYE);
        ST7735_FillRect(x + 4, 45, 1, 2, PET_EYE);
    } else if (face == FACE_SLEEP || blink) {
        ST7735_FillRect(x, 46, 5, 1, PET_EYE);
    } else {
        int16_t y = face == FACE_TIRED ? 44 : 42;
        int16_t height = face == FACE_TIRED ? 4 : 7;
        ST7735_FillRect(x + 1, y, 3, height, PET_EYE);
        ST7735_FillRect(x, y + 1, 5, height - 2, PET_EYE);
    }
}

static void draw_pet_face(PetFace face, bool blink)
{
    ST7735_FillRect(49, 41, 30, 12, PET_FUR);
    ST7735_FillRect(49, 49, 6, 3, PET_CHEEK);
    ST7735_FillRect(73, 49, 6, 3, PET_CHEEK);
    draw_eye(51, face, blink);
    draw_eye(72, face, blink);
    if (face == FACE_HUNGRY || face == FACE_SLEEP) {
        rounded_rect(61, 48, 6, 4, PET_EYE);
    } else {
        ST7735_FillRect(59, 48, 1, 2, PET_EYE);
        ST7735_FillRect(60, 50, 3, 1, PET_EYE);
        ST7735_FillRect(63, 49, 2, 1, PET_EYE);
        ST7735_FillRect(65, 50, 3, 1, PET_EYE);
        ST7735_FillRect(68, 48, 1, 2, PET_EYE);
    }
}

static void draw_pet_status(const PetView *view)
{
    const char *label = "TOUCH ME";
    uint16_t color = muted;
    if (view->notice == NOTICE_WAIT) {
        label = "WAIT";
        color = amber;
    } else if (view->notice == NOTICE_LOW_ENERGY) {
        label = "LOW ENERGY";
        color = coral;
    } else if (view->notice == NOTICE_SNACK_FED) {
        label = "SNACK FED";
        color = amber;
    } else if (view->notice == NOTICE_ENERGY_FULL) {
        label = "ENERGY FULL";
        color = mint;
    } else if (view->face == FACE_HAPPY) {
        label = "HAPPY";
        color = mint;
    } else if (view->face == FACE_HUNGRY) {
        label = "HUNGRY";
        color = amber;
    } else if (view->face == FACE_TIRED) {
        label = "TIRED";
        color = coral;
    } else if (view->face == FACE_SLEEP) {
        label = "Z Z Z";
        color = mint;
    }
    ST7735_FillRect(8, 78, 112, 8, panel);
    centered(79, label, 1, color);
}

static void draw_bar(const char *label, int16_t y, uint8_t value, uint16_t color, bool whole_page)
{
    char number[4];
    char *end;
    int16_t fill = (int16_t)((uint16_t)value * 47u / 100u);
    if (whole_page) {
        text_at(7, y, label, 1, muted);
    }
    ST7735_FillRect(46, y, fill, 7, color);
    ST7735_FillRect(46 + fill, y, 47 - fill, 7, track);
    ST7735_FillRect(98, y, 24, 7, background);
    end = decimal(number, value);
    text_at(122 - (int16_t)(end - number) * 6, y, number, 1, ink);
}

static void draw_menu(PetMenu selected)
{
    static const char *const labels[MENU_COUNT] = {"FEED", "NAP", "BOOST", "PLAY", "CATCH", "SHAKE"};
    static const int16_t label_widths[MENU_COUNT] = {23, 17, 29, 23, 29, 29};
    unsigned item;
    for (item = 0; item < MENU_COUNT; ++item) {
        bool active = item == (unsigned)selected;
        int16_t width = 36;
        int16_t x = 6 + (int16_t)(item % 3u) * 40;
        int16_t y = 124 + (int16_t)(item / 3u) * 14;
        rounded_rect(x, y, width, 12, active ? mint : panel);
        text_at(x + (width - label_widths[item]) / 2, y + 3,
                labels[item], 1, active ? background : ink);
    }
}

static int16_t catch_lane_x(uint8_t lane)
{
    return 20 + (int16_t)lane * 22;
}

static int16_t catch_item_y(uint8_t row)
{
    return 45 + (int16_t)row * 9;
}

static void draw_catch_score(const PetView *view, bool result)
{
    char score[] = "FOOD 0/0";
    char misses[] = "MISS 0/0";
    score[5] = (char)('0' + view->catch_score);
    score[7] = (char)('0' + CATCH_GOAL);
    misses[5] = (char)('0' + view->catch_misses);
    misses[7] = (char)('0' + CATCH_MAX_MISSES);
    if (result) {
        centered(81, score, 1, amber);
        centered(98, misses, 1, coral);
    } else {
        ST7735_FillRect(6, 25, 116, 8, background);
        text_at(6, 25, score, 1, amber);
        text_at(74, 25, misses, 1, coral);
    }
}

static void draw_catch(const PetView *view, bool whole_page)
{
    unsigned lane;
    int16_t x, y;

    if (whole_page) {
        rounded_rect(6, 37, 116, 89, panel);
        for (lane = 1u; lane < CATCH_LANES; ++lane) {
            ST7735_FillRect(catch_lane_x((uint8_t)lane) - 11, 40, 1, 83, track);
        }
        centered(132, "LEFT / RIGHT", 1, muted);
        centered(148, "UP TO GO BACK", 1, muted);
    }
    if (whole_page || view->catch_score != previous.catch_score ||
        view->catch_misses != previous.catch_misses) {
        draw_catch_score(view, false);
    }
    if (whole_page || view->catch_lane != previous.catch_lane ||
        view->catch_row != previous.catch_row || view->catch_rock != previous.catch_rock) {
        if (!whole_page) {
            ST7735_FillRect(catch_lane_x(previous.catch_lane) - 5,
                            catch_item_y(previous.catch_row), 10, 8, panel);
        }
        x = catch_lane_x(view->catch_lane);
        y = catch_item_y(view->catch_row);
        rounded_rect(x - 5, y, 10, 8, view->catch_rock ? coral : amber);
        ST7735_FillRect(x - 1, y + 2, 2, 2, view->catch_rock ? face_ink : ink);
    }
    if (whole_page || view->catch_player != previous.catch_player) {
        if (!whole_page) {
            ST7735_FillRect(catch_lane_x(previous.catch_player) - 8, 110, 16, 12, panel);
        }
        x = catch_lane_x(view->catch_player);
        draw_pet_head_icon(x - 5, 112);
    }
}

enum { SNAKE_CELL = 11, SNAKE_GRID_X = 9, SNAKE_GRID_Y = 34 };

typedef enum { TILE_EMPTY, TILE_HEAD, TILE_TAIL, TILE_FOOD } SnakeTile;

static SnakeTile snake_tile(const PetView *view, uint8_t col, uint8_t row)
{
    unsigned segment;

    for (segment = 0; segment < view->snake_length; ++segment) {
        if (view->snake_x[segment] == col && view->snake_y[segment] == row) {
            return segment == 0u ? TILE_HEAD : TILE_TAIL;
        }
    }
    return view->snake_food_x == col && view->snake_food_y == row ? TILE_FOOD : TILE_EMPTY;
}

static void draw_snake_tile(uint8_t col, uint8_t row, SnakeTile tile)
{
    int16_t x = SNAKE_GRID_X + col * SNAKE_CELL;
    int16_t y = SNAKE_GRID_Y + row * SNAKE_CELL;

    ST7735_FillRect(x + 1, y + 1, SNAKE_CELL - 1, SNAKE_CELL - 1, panel);
    if (tile == TILE_HEAD) {
        draw_pet_head_icon(x + 1, y + 2);
    } else if (tile == TILE_TAIL) {
        rounded_rect(x + 2, y + 2, 7, 7, mint);
        ST7735_FillRect(x + 4, y + 5, 3, 1, face_ink);
    } else if (tile == TILE_FOOD) {
        rounded_rect(x + 2, y + 2, 7, 7, amber);
        ST7735_FillRect(x + 4, y + 3, 2, 2, ink);
    }
}

static void draw_snake_score(const PetView *view, bool result)
{
    char score[] = "FOOD 0/0";
    score[5] = (char)('0' + view->snake_score);
    score[7] = (char)('0' + SNAKE_GOAL);
    if (result) {
        centered(84, score, 1, amber);
    } else {
        ST7735_FillRect(6, 24, 54, 8, background);
        text_at(6, 24, score, 1, amber);
    }
}

static void draw_snake(const PetView *view, bool whole_page)
{
    uint8_t row, col;

    if (whole_page) {
        ST7735_FillRect(SNAKE_GRID_X, SNAKE_GRID_Y,
                        SNAKE_COLS * SNAKE_CELL + 1, SNAKE_ROWS * SNAKE_CELL + 1, panel);
        for (col = 0; col <= SNAKE_COLS; ++col) {
            ST7735_FillRect(SNAKE_GRID_X + col * SNAKE_CELL, SNAKE_GRID_Y,
                            1, SNAKE_ROWS * SNAKE_CELL + 1, track);
        }
        for (row = 0; row <= SNAKE_ROWS; ++row) {
            ST7735_FillRect(SNAKE_GRID_X, SNAKE_GRID_Y + row * SNAKE_CELL,
                            SNAKE_COLS * SNAKE_CELL + 1, 1, track);
        }
        text_at(68, 24, "PET SNAKE", 1, mint);
        centered(138, "ARROWS TO STEER", 1, muted);
        centered(150, "OK TO EXIT", 1, muted);
    }
    if (whole_page || view->snake_score != previous.snake_score) {
        draw_snake_score(view, false);
    }
    if (!whole_page && view->snake_x[0] == previous.snake_x[0] &&
        view->snake_y[0] == previous.snake_y[0]) {
        return;
    }
    for (row = 0; row < SNAKE_ROWS; ++row) {
        for (col = 0; col < SNAKE_COLS; ++col) {
            SnakeTile tile = snake_tile(view, col, row);
            if ((whole_page && tile != TILE_EMPTY) ||
                (!whole_page && tile != snake_tile(&previous, col, row))) {
                draw_snake_tile(col, row, tile);
            }
        }
    }
}

static void draw_game(const PetView *view)
{
    char round[] = "ROUND 1/3";
    char time[10];
    const char *status = "READY";
    const char *hint = "RELEASE BUTTONS";
    uint16_t color = muted;

    if (view->round >= 1u && view->round <= 3u) {
        round[6] = (char)('0' + view->round);
    }
    if (view->phase == GAME_WAIT) {
        status = "WAIT";
        hint = "WATCH GREEN LED";
        color = amber;
    } else if (view->phase == GAME_GO) {
        status = "GO!";
        hint = "PRESS OK";
        color = mint;
    } else if (view->phase == GAME_FEEDBACK) {
        hint = view->round >= 3u ? "FINAL RESULT" : "NEXT ROUND";
        if (view->notice == NOTICE_EARLY || view->notice == NOTICE_TIMEOUT) {
            status = view->notice == NOTICE_EARLY ? "EARLY" : "TIMEOUT";
            color = coral;
        } else {
            milliseconds(time, view->reaction_ms);
            status = time;
            color = mint;
        }
    }

    ST7735_FillRect(14, 42, 100, 68, panel);
    centered(46, round, 1, muted);
    centered(64, status, 2, color);
    centered(92, hint, 1, muted);
}

static void draw_result(const PetView *view)
{
    char time[10];
    char valid[] = "VALID 0/3";
    valid[6] = (char)('0' + view->valid_count);
    centered(44, "RESULT", 2, ink);
    centered(69, "AVERAGE", 1, muted);
    if (view->valid_count == 0u) {
        centered(85, "NO VALID", 2, coral);
    } else {
        milliseconds(time, view->average_ms);
        centered(85, time, 2, mint);
    }
    centered(111, valid, 1, muted);
}

void PetUI_Init(void)
{
    ST7735_Init();
    has_frame = false;
}

void PetUI_Render(const PetView *view)
{
    bool whole_page = !has_frame || view->mode != previous.mode;
    if (whole_page) {
        ST7735_FillScreen(background);
    }
    if (view->mode == PET_HOME || view->mode == PET_SLEEP) {
        bool head_changed = whole_page || view->ear_pose != previous.ear_pose;
        if (whole_page) {
            draw_pet_body();
            if (view->mode == PET_HOME) {
                centered(153, "UP/DOWN MENU  OK", 1, muted);
            } else {
                centered(134, "SLEEPING", 1, mint);
                centered(149, "TOUCH / OK WAKE", 1, muted);
            }
        }
        if (head_changed) {
            draw_pet_head(view->ear_pose);
        }
        if (head_changed || view->face != previous.face || view->blink != previous.blink) {
            draw_pet_face(view->face, view->blink);
        }
        if (whole_page || view->face != previous.face || view->notice != previous.notice) {
            draw_pet_status(view);
        }
        if (whole_page || view->fullness != previous.fullness) {
            draw_bar("FOOD", 94, view->fullness, amber, whole_page);
        }
        if (whole_page || view->energy != previous.energy) {
            draw_bar("ENERGY", 105, view->energy, mint, whole_page);
        }
        if (whole_page || view->mood != previous.mood) {
            draw_bar("MOOD", 116, view->mood, coral, whole_page);
        }
        if (view->mode == PET_HOME && (whole_page || view->menu != previous.menu)) {
            draw_menu(view->menu);
        }
    } else if (view->mode == PET_GAME) {
        if (whole_page) {
            rounded_rect(6, 25, 116, 112, panel);
            centered(149, "UP TO CANCEL", 1, muted);
        }
        if (whole_page || view->round != previous.round || view->phase != previous.phase ||
            view->notice != previous.notice || view->reaction_ms != previous.reaction_ms) {
            draw_game(view);
        }
    } else if (view->mode == PET_CATCH) {
        draw_catch(view, whole_page);
    } else if (view->mode == PET_SNAKE) {
        draw_snake(view, whole_page);
    } else if (whole_page) {
        rounded_rect(6, 25, 116, 112, panel);
        if (view->mode == PET_CATCH_RESULT) {
            const bool won = view->catch_score == CATCH_GOAL;
            centered(49, won ? "WIN!" : "TRY AGAIN", 2, won ? mint : coral);
            draw_catch_score(view, true);
        } else if (view->mode == PET_SNAKE_RESULT) {
            const bool won = view->snake_score == SNAKE_GOAL;
            centered(49, won ? "WIN!" : "TRY AGAIN", 2, won ? mint : coral);
            draw_snake_score(view, true);
        } else {
            draw_result(view);
        }
        centered(149, "OK TO GO HOME", 1, muted);
    }
    if (whole_page || view->demo != previous.demo || view->snacks != previous.snacks) {
        draw_header(view);
    }
    previous = *view;
    has_frame = true;
}
