/*=============================================================================
 * ST7735.c
 *   Hardware layer: SPI0 (SSI0) + 3 control pins + panel initialisation.
 *   Every byte sent here goes through SSI0 at 8 MHz, SPI mode 0.
 *===========================================================================*/
#include <stdint.h>
#include <stdbool.h>

#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/ssi.h"
#include "driverlib/pin_map.h"
#include "inc/hw_memmap.h"

#include "ST7735.h"

/*-----------------------------------------------------------------------------
 * Control pins
 *---------------------------------------------------------------------------*/
#define CS_PORT     GPIO_PORTB_BASE
#define CS_PIN      GPIO_PIN_1
#define DC_PORT     GPIO_PORTC_BASE
#define DC_PIN      GPIO_PIN_6
#define RST_PORT    GPIO_PORTE_BASE
#define RST_PIN     GPIO_PIN_5

#define CS_LOW()    GPIOPinWrite(CS_PORT,  CS_PIN,  0)
#define CS_HIGH()   GPIOPinWrite(CS_PORT,  CS_PIN,  CS_PIN)
#define DC_LOW()    GPIOPinWrite(DC_PORT,  DC_PIN,  0)
#define DC_HIGH()   GPIOPinWrite(DC_PORT,  DC_PIN,  DC_PIN)
#define RST_LOW()   GPIOPinWrite(RST_PORT, RST_PIN, 0)
#define RST_HIGH()  GPIOPinWrite(RST_PORT, RST_PIN, RST_PIN)

/*-----------------------------------------------------------------------------
 * ST7735 commands
 *---------------------------------------------------------------------------*/
#define ST7735_SWRESET   0x01
#define ST7735_SLPOUT    0x11
#define ST7735_NORON     0x13
#define ST7735_INVOFF    0x20
#define ST7735_DISPON    0x29
#define ST7735_CASET     0x2A
#define ST7735_RASET     0x2B
#define ST7735_RAMWR     0x2C
#define ST7735_MADCTL    0x36
#define ST7735_COLMOD    0x3A
#define ST7735_FRMCTR1   0xB1
#define ST7735_FRMCTR2   0xB2
#define ST7735_FRMCTR3   0xB3
#define ST7735_INVCTR    0xB4
#define ST7735_PWCTR1    0xC0
#define ST7735_PWCTR2    0xC1
#define ST7735_PWCTR3    0xC2
#define ST7735_PWCTR4    0xC3
#define ST7735_PWCTR5    0xC4
#define ST7735_VMCTR1    0xC5
#define ST7735_GMCTRP1   0xE0
#define ST7735_GMCTRN1   0xE1

/* MADCTL value:
 *   0x00 = normal portrait, RGB order   (default)
 *   0x08 = normal portrait, BGR order   -> use this if red and blue are swapped
 *   0xC0 = 180 degree rotated portrait                                          */
#define ST7735_MADCTL_VALUE   0x00

/* SPI clock: 8 MHz is fast enough for a smooth clock and still reliable on
 * long jumper wires (the panel accepts up to ~15 MHz).                        */
#define ST7735_SPI_BITRATE    8000000

/*=============================================================================
 * Low level SPI
 *===========================================================================*/
void Delay_ms(uint32_t ms)
{
    SysCtlDelay((SysCtlClockGet() / 3000u) * ms);
}

/* Push one byte. SSI echoes every transmitted byte into the RX FIFO, so the
 * FIFO is drained here - otherwise it would fill up and block the transfer.  */
static void SPI_WriteByte(uint8_t data)
{
    uint32_t dummy;

    while (SSIDataPutNonBlocking(SSI0_BASE, (uint32_t)data) == 0) {
        while (SSIDataGetNonBlocking(SSI0_BASE, &dummy) != 0) {
        }
    }
    (void)SSIDataGetNonBlocking(SSI0_BASE, &dummy);
}

/* Wait until the shift register is empty and the RX FIFO is clean. */
static void SPI_Flush(void)
{
    uint32_t dummy;

    while (SSIBusy(SSI0_BASE)) {
    }
    while (SSIDataGetNonBlocking(SSI0_BASE, &dummy) != 0) {
    }
}

static void ST7735_WriteCmd(uint8_t cmd)
{
    DC_LOW();
    CS_LOW();
    SPI_WriteByte(cmd);
    SPI_Flush();
    CS_HIGH();
}

static void ST7735_WriteData(uint8_t data)
{
    DC_HIGH();
    CS_LOW();
    SPI_WriteByte(data);
    SPI_Flush();
    CS_HIGH();
}

/* Send "count" pixels of one colour with CS held low for the whole burst. */
static void ST7735_WriteColor(uint16_t color, uint32_t count)
{
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFF);

    DC_HIGH();
    CS_LOW();
    while (count--) {
        SPI_WriteByte(hi);
        SPI_WriteByte(lo);
    }
    SPI_Flush();
    CS_HIGH();
}

/*=============================================================================
 * Panel bring-up
 *===========================================================================*/
static void ST7735_HardReset(void)
{
    RST_HIGH();
    Delay_ms(5);
    RST_LOW();
    Delay_ms(20);
    RST_HIGH();
    Delay_ms(120);
}

void ST7735_Init(void)
{
    /* ---- clocks -------------------------------------------------------- */
    SysCtlPeripheralEnable(SYSCTL_PERIPH_SSI0);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOB);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOC);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);
    while (SysCtlPeripheralReady(SYSCTL_PERIPH_SSI0) == false) {
    }

    /* ---- pins ---------------------------------------------------------- */
    GPIOPinConfigure(GPIO_PA2_SSI0CLK);
    GPIOPinConfigure(GPIO_PA5_SSI0TX);
    GPIOPinTypeSSI(GPIO_PORTA_BASE, GPIO_PIN_2 | GPIO_PIN_5);

    GPIOPinTypeGPIOOutput(CS_PORT,  CS_PIN);
    GPIOPinTypeGPIOOutput(DC_PORT,  DC_PIN);
    GPIOPinTypeGPIOOutput(RST_PORT, RST_PIN);

    CS_HIGH();
    DC_HIGH();
    RST_HIGH();

    /* ---- SSI0: master, mode 0, 8 bit ----------------------------------- */
    SSIConfigSetExpClk(SSI0_BASE, SysCtlClockGet(), SSI_FRF_MOTO_MODE_0,
                       SSI_MODE_MASTER, ST7735_SPI_BITRATE, 8);
    SSIEnable(SSI0_BASE);

    /* ---- panel --------------------------------------------------------- */
    ST7735_HardReset();

    ST7735_WriteCmd(ST7735_SWRESET);
    Delay_ms(150);
    ST7735_WriteCmd(ST7735_SLPOUT);
    Delay_ms(150);

    ST7735_WriteCmd(ST7735_FRMCTR1);
    ST7735_WriteData(0x01); ST7735_WriteData(0x2C); ST7735_WriteData(0x2D);

    ST7735_WriteCmd(ST7735_FRMCTR2);
    ST7735_WriteData(0x01); ST7735_WriteData(0x2C); ST7735_WriteData(0x2D);

    ST7735_WriteCmd(ST7735_FRMCTR3);
    ST7735_WriteData(0x01); ST7735_WriteData(0x2C); ST7735_WriteData(0x2D);
    ST7735_WriteData(0x01); ST7735_WriteData(0x2C); ST7735_WriteData(0x2D);

    ST7735_WriteCmd(ST7735_INVCTR);
    ST7735_WriteData(0x07);

    ST7735_WriteCmd(ST7735_PWCTR1);
    ST7735_WriteData(0xA2); ST7735_WriteData(0x02); ST7735_WriteData(0x84);
    ST7735_WriteCmd(ST7735_PWCTR2);
    ST7735_WriteData(0xC5);
    ST7735_WriteCmd(ST7735_PWCTR3);
    ST7735_WriteData(0x0A); ST7735_WriteData(0x00);
    ST7735_WriteCmd(ST7735_PWCTR4);
    ST7735_WriteData(0x8A); ST7735_WriteData(0x2A);
    ST7735_WriteCmd(ST7735_PWCTR5);
    ST7735_WriteData(0x8A); ST7735_WriteData(0xEE);
    ST7735_WriteCmd(ST7735_VMCTR1);
    ST7735_WriteData(0x0E);

    ST7735_WriteCmd(ST7735_MADCTL);
    ST7735_WriteData(ST7735_MADCTL_VALUE);

    ST7735_WriteCmd(ST7735_COLMOD);
    ST7735_WriteData(0x05);                 /* 16 bit / pixel (RGB565)      */

    ST7735_WriteCmd(ST7735_GMCTRP1);
    ST7735_WriteData(0x02); ST7735_WriteData(0x1C); ST7735_WriteData(0x07);
    ST7735_WriteData(0x12); ST7735_WriteData(0x37); ST7735_WriteData(0x32);
    ST7735_WriteData(0x29); ST7735_WriteData(0x2D); ST7735_WriteData(0x29);
    ST7735_WriteData(0x25); ST7735_WriteData(0x2B); ST7735_WriteData(0x39);
    ST7735_WriteData(0x00); ST7735_WriteData(0x01); ST7735_WriteData(0x03);
    ST7735_WriteData(0x10);

    ST7735_WriteCmd(ST7735_GMCTRN1);
    ST7735_WriteData(0x03); ST7735_WriteData(0x1D); ST7735_WriteData(0x07);
    ST7735_WriteData(0x06); ST7735_WriteData(0x2E); ST7735_WriteData(0x2C);
    ST7735_WriteData(0x29); ST7735_WriteData(0x2D); ST7735_WriteData(0x2E);
    ST7735_WriteData(0x2E); ST7735_WriteData(0x37); ST7735_WriteData(0x3F);
    ST7735_WriteData(0x00); ST7735_WriteData(0x00); ST7735_WriteData(0x02);
    ST7735_WriteData(0x10);

    ST7735_WriteCmd(ST7735_INVOFF);
    ST7735_WriteCmd(ST7735_NORON);
    Delay_ms(10);

    ST7735_WriteCmd(ST7735_DISPON);
    Delay_ms(120);
}

/*=============================================================================
 * Drawing primitives
 *===========================================================================*/
void ST7735_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    x0 = (uint16_t)(x0 + X_OFFSET);
    x1 = (uint16_t)(x1 + X_OFFSET);
    y0 = (uint16_t)(y0 + Y_OFFSET);
    y1 = (uint16_t)(y1 + Y_OFFSET);

    ST7735_WriteCmd(ST7735_CASET);
    ST7735_WriteData((uint8_t)(x0 >> 8)); ST7735_WriteData((uint8_t)x0);
    ST7735_WriteData((uint8_t)(x1 >> 8)); ST7735_WriteData((uint8_t)x1);

    ST7735_WriteCmd(ST7735_RASET);
    ST7735_WriteData((uint8_t)(y0 >> 8)); ST7735_WriteData((uint8_t)y0);
    ST7735_WriteData((uint8_t)(y1 >> 8)); ST7735_WriteData((uint8_t)y1);

    ST7735_WriteCmd(ST7735_RAMWR);
}

void ST7735_DrawPixel(int16_t x, int16_t y, uint16_t color)
{
    if ((x < 0) || (y < 0) || (x >= ST7735_WIDTH) || (y >= ST7735_HEIGHT)) {
        return;
    }
    ST7735_SetWindow((uint16_t)x, (uint16_t)y, (uint16_t)x, (uint16_t)y);
    ST7735_WriteColor(color, 1);
}

void ST7735_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    int16_t x1, y1;

    if ((w <= 0) || (h <= 0)) {
        return;
    }
    x1 = (int16_t)(x + w - 1);
    y1 = (int16_t)(y + h - 1);

    if (x  < 0) { x = 0; }
    if (y  < 0) { y = 0; }
    if (x1 >= ST7735_WIDTH)  { x1 = ST7735_WIDTH  - 1; }
    if (y1 >= ST7735_HEIGHT) { y1 = ST7735_HEIGHT - 1; }
    if ((x > x1) || (y > y1)) {
        return;
    }

    ST7735_SetWindow((uint16_t)x, (uint16_t)y, (uint16_t)x1, (uint16_t)y1);
    ST7735_WriteColor(color, (uint32_t)(x1 - x + 1) * (uint32_t)(y1 - y + 1));
}

void ST7735_FillScreen(uint16_t color)
{
    ST7735_FillRect(0, 0, ST7735_WIDTH, ST7735_HEIGHT, color);
}
