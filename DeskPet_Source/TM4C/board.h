#ifndef PET_BOARD_H
#define PET_BOARD_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SW1_SHORT, SW1_LONG, SW1_PRESS, SW2_SHORT, SW2_PRESS, TOUCH_PRESS,
    BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT
} InputKind;

typedef struct {
    InputKind kind;
    uint32_t at_ms;
} InputEvent;

void Board_Init(void);
void Board_TickISR(void);
uint32_t Board_NowMs(void);
bool Board_PopInput(InputEvent *event);
bool Board_KeysReleased(void);
void Board_FlushInputs(void);
void Board_SetGameLed(bool on);
void Board_Beep(void);
void Board_UpdateServo(uint32_t now);
void Board_CelebrateWin(const char *game);

#endif
