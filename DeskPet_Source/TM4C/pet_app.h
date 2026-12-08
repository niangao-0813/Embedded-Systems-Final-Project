#ifndef PET_APP_H
#define PET_APP_H

#include <stdbool.h>
#include <stdint.h>
#include "board.h"

typedef enum PetMode {
    PET_HOME, PET_SLEEP, PET_GAME, PET_RESULT, PET_CATCH, PET_CATCH_RESULT,
    PET_SNAKE, PET_SNAKE_RESULT
} PetMode;
typedef enum PetFace { FACE_IDLE, FACE_HUNGRY, FACE_TIRED, FACE_HAPPY, FACE_SLEEP } PetFace;
typedef enum PetEarPose { EARS_REST, EARS_UP, EARS_DOWN } PetEarPose;
typedef enum PetMenu {
    MENU_FEED, MENU_SLEEP, MENU_BOOST, MENU_PLAY, MENU_CATCH, MENU_SNAKE, MENU_COUNT
} PetMenu;
typedef enum GamePhase { GAME_READY, GAME_WAIT, GAME_GO, GAME_FEEDBACK } GamePhase;
typedef enum PetNotice {
    NOTICE_NONE, NOTICE_WAIT, NOTICE_LOW_ENERGY, NOTICE_EARLY, NOTICE_TIMEOUT, NOTICE_REACTION,
    NOTICE_SNACK_FED, NOTICE_ENERGY_FULL
} PetNotice;

enum {
    GAME_ROUNDS = 3,
    CATCH_LANES = 5, CATCH_ROWS = 7, CATCH_GOAL = 8, CATCH_MAX_MISSES = 3,
    CATCH_REWARD = 3, PET_MAX_SNACKS = 99,
    SNAKE_COLS = 10, SNAKE_ROWS = 9, SNAKE_GOAL = 8, SNAKE_REWARD = 3,
    SNAKE_START_LENGTH = 3, SNAKE_MAX_LENGTH = SNAKE_START_LENGTH + SNAKE_GOAL
};

typedef struct PetView {
    PetMode mode;
    PetFace face;
    PetEarPose ear_pose;
    PetMenu menu;
    GamePhase phase;
    PetNotice notice;
    bool demo;
    bool blink;
    uint8_t fullness;
    uint8_t energy;
    uint8_t mood;
    uint8_t snacks;
    uint8_t catch_score;
    uint8_t catch_misses;
    uint8_t catch_player;
    uint8_t catch_lane;
    uint8_t catch_row;
    bool catch_rock;
    uint8_t snake_length;
    uint8_t snake_score;
    uint8_t snake_x[SNAKE_MAX_LENGTH];
    uint8_t snake_y[SNAKE_MAX_LENGTH];
    uint8_t snake_food_x;
    uint8_t snake_food_y;
    uint8_t round;
    uint8_t valid_count;
    uint32_t reaction_ms;
    uint32_t average_ms;
} PetView;

void PetApp_Init(uint32_t now);
void PetApp_Handle(InputEvent event);
void PetApp_Update(uint32_t now, bool keys_released);
const PetView *PetApp_View(void);

#endif
