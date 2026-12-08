/*=============================================================================
 * ST7735.h
 *   1.8" ST7735S TFT (128 x 160) driver - hardware layer only.
 *
 *   This file only knows about pixels and rectangles. Everything that looks
 *   like graphics (lines, circles, hands) is in GFX.c / ClockFace.c.
 *
 *   Pin map (same as Lab 2, so the old wiring can be reused):
 *     PA2 -> SCL   (SSI0Clk)
 *     PA5 -> SDA   (SSI0Tx / MOSI)
 *     PB1 -> CS
 *     PC6 -> D/C
 *     PE5 -> RESET
 *===========================================================================*/
#ifndef ST7735_H
#define ST7735_H

#include <stdint.h>

#define ST7735_WIDTH    128
#define ST7735_HEIGHT   160

/* Some panels have a small internal RAM offset. If the picture is shifted by
 * a couple of pixels, try 2/1 or 0/24 here.                               */
#define X_OFFSET        0
#define Y_OFFSET        0

/* ---- RGB565 colours ---------------------------------------------------- */
#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_RED       0xF800
#define COLOR_GREEN     0x07E0
#define COLOR_BLUE      0x001F
#define COLOR_YELLOW    0xFFE0
#define COLOR_CYAN      0x07FF
#define COLOR_MAGENTA   0xF81F
#define COLOR_ORANGE    0xFD20
#define COLOR_GRAY      0x8410

/* ---- API --------------------------------------------------------------- */
void Delay_ms(uint32_t ms);
void ST7735_Init(void);
void ST7735_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void ST7735_FillScreen(uint16_t color);
void ST7735_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void ST7735_DrawPixel(int16_t x, int16_t y, uint16_t color);

#endif /* ST7735_H */
