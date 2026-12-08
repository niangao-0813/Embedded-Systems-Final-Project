#include "board.h"

#include "inc/hw_gpio.h"
#include "inc/hw_memmap.h"
#include "inc/hw_timer.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/interrupt.h"
#include "driverlib/pin_map.h"
#include "driverlib/sysctl.h"
#include "driverlib/systick.h"
#include "driverlib/timer.h"
#include "driverlib/uart.h"

enum {
    SW1_PIN = GPIO_PIN_4,
    SW2_PIN = GPIO_PIN_0,
    GREEN_PIN = GPIO_PIN_3,
    TOUCH_PIN = GPIO_PIN_0,  /* PE0, J2.03, Keyes S. */
    BUZZER_PIN = GPIO_PIN_1, /* PE1, J3.07, high-level module I/O. */
    QUEUE_SIZE = 32,
    KEY_DEBOUNCE_MS = 20,
    HOLD_MS = 800,
    TOUCH_SAMPLE_MS = 5,
    TOUCH_DEBOUNCE_MS = 30,
    TOUCH_WARMUP_MS = 1000,
    BUZZ_MS = 100,
    SERVO_PERIOD_US = 20000,
    SERVO_CENTER_US = 1500,
    SERVO_LEFT_US = 1250,
    SERVO_RIGHT_US = 1750,
    SERVO_STEP_MS = 250
};

typedef struct {
    bool stable;
    bool candidate;
    bool blocked;
    bool long_sent;
    uint32_t candidate_at;
    uint32_t pressed_at;
} InputState;

typedef struct {
    uint32_t port;
    uint8_t pin;
    InputKind press;
} PanelButton;

static const PanelButton direction_buttons[] = {
    {GPIO_PORTB_BASE, GPIO_PIN_5, BUTTON_UP},    /* Yellow, J1.02. */
    {GPIO_PORTE_BASE, GPIO_PIN_4, BUTTON_DOWN},  /* Green, J1.05. */
    {GPIO_PORTB_BASE, GPIO_PIN_4, BUTTON_LEFT},  /* Red, J1.07. */
    {GPIO_PORTA_BASE, GPIO_PIN_6, BUTTON_RIGHT}  /* Blue, J1.09. */
};
enum { DIRECTION_COUNT = sizeof(direction_buttons) / sizeof(direction_buttons[0]) };

static volatile uint32_t ticks_ms;
static volatile uint8_t head;
static volatile uint8_t tail;
static volatile bool queue_overflow;
static volatile InputEvent queue[QUEUE_SIZE];
static volatile bool keys_released;
static InputState sw1;
static InputState sw2;
static InputState touch;
static InputState panel_directions[DIRECTION_COUNT];
static InputState panel_ok;
static bool direction_idle[DIRECTION_COUNT];
static bool ok_idle;
static uint8_t touch_sample_count;
static bool touch_ready;
static volatile bool buzzer_on;
static volatile uint32_t beep_started;
static const uint16_t servo_wag_us[] = {
    SERVO_LEFT_US, SERVO_RIGHT_US, SERVO_LEFT_US, SERVO_RIGHT_US,
    SERVO_LEFT_US, SERVO_RIGHT_US, SERVO_CENTER_US
};
enum { SERVO_POSITION_COUNT = sizeof(servo_wag_us) / sizeof(servo_wag_us[0]) };
static unsigned servo_next_position = SERVO_POSITION_COUNT;
static uint32_t servo_step_at;
static uint32_t servo_ticks_per_us;
static uint32_t servo_reload;

static void push(InputKind kind, uint32_t now)
{
    uint8_t next = (uint8_t)((head + 1u) % QUEUE_SIZE);

    if (next == tail) {
        queue_overflow = true;
        return;
    }
    queue[head].kind = kind;
    queue[head].at_ms = now;
    head = next;
}

static bool changed(InputState *input, bool raw, uint32_t now,
                    uint32_t debounce_ms)
{
    if (raw != input->candidate) {
        input->candidate = raw;
        input->candidate_at = now;
    }
    if ((input->stable == raw) ||
        ((uint32_t)(now - input->candidate_at) < debounce_ms)) {
        return false;
    }
    input->stable = raw;
    return true;
}

static bool button_edge(InputState *button, bool raw, uint32_t now)
{
    bool edge = changed(button, raw, now, KEY_DEBOUNCE_MS);

    if (button->blocked) {
        if (!raw && !button->stable &&
            (uint32_t)(now - button->candidate_at) >= KEY_DEBOUNCE_MS) {
            button->blocked = false;
        }
        return false;
    }
    return edge;
}

static void sample_button(InputState *button, bool raw, bool first,
                          uint32_t now)
{
    bool edge = button_edge(button, raw, now);

    if (button->blocked) {
        return;
    }

    if (edge && button->stable) {
        button->pressed_at = now;
        button->long_sent = false;
        push(first ? SW1_PRESS : SW2_PRESS, now);
    } else if (edge && !button->long_sent) {
        if ((uint32_t)(button->candidate_at - button->pressed_at) < HOLD_MS) {
            push(first ? SW1_SHORT : SW2_SHORT, now);
        } else if (first) {
            /* The release may begin on the very tick the hold reaches 800 ms. */
            push(SW1_LONG, now);
        }
    }

    if (button->stable && raw && !button->long_sent &&
        (uint32_t)(now - button->pressed_at) >= HOLD_MS) {
        button->long_sent = true;
        if (first) {
            push(SW1_LONG, now);
        }
    }
}

static void sample_touch(uint32_t now)
{
    bool raw = GPIOPinRead(GPIO_PORTE_BASE, TOUCH_PIN) != 0;
    bool edge = changed(&touch, raw, now, TOUCH_DEBOUNCE_MS);

    if (!touch_ready) {
        if (now < TOUCH_WARMUP_MS) {
            return;
        }
        touch_ready = true;
    }
    if (touch.blocked) {
        if (!raw && !touch.stable &&
            (uint32_t)(now - touch.candidate_at) >= TOUCH_DEBOUNCE_MS) {
            touch.blocked = false;
        }
        return;
    }
    if (edge && touch.stable) {
        push(TOUCH_PRESS, now);
    }
}

static void enable_peripheral(uint32_t peripheral)
{
    SysCtlPeripheralEnable(peripheral);
    while (!SysCtlPeripheralReady(peripheral)) {
    }
}

static bool read_high(uint32_t port, uint8_t pin)
{
    return GPIOPinRead(port, pin) != 0;
}

static bool configure_panel_button(uint32_t port, uint8_t pin)
{
    bool idle_high;

    /* The module defines its idle level. Match it with a weak pull so an
       unplugged input also stays at the idle level after initialization. */
    GPIOPinTypeGPIOInput(port, pin);
    SysCtlDelay(SysCtlClockGet() / 3000u);
    idle_high = read_high(port, pin);
    GPIOPadConfigSet(port, pin, GPIO_STRENGTH_2MA,
                     idle_high ? GPIO_PIN_TYPE_STD_WPU : GPIO_PIN_TYPE_STD_WPD);
    return idle_high;
}

static void configure_voice_serial(void)
{
    enable_peripheral(SYSCTL_PERIPH_GPIOC);
    enable_peripheral(SYSCTL_PERIPH_UART4);
    GPIOPinConfigure(GPIO_PC5_U4TX);
    GPIOPinTypeUART(GPIO_PORTC_BASE, GPIO_PIN_5);
    UARTConfigSetExpClk(UART4_BASE, SysCtlClockGet(), 115200u,
                        UART_CONFIG_WLEN_8 | UART_CONFIG_STOP_ONE | UART_CONFIG_PAR_NONE);
}

static void servo_set_pulse(uint16_t pulse_us)
{
    /* Timer 3A counts down from reload and drives PB2 low at the match. */
    uint32_t match = servo_reload - pulse_us * servo_ticks_per_us;

    TimerPrescaleMatchSet(TIMER3_BASE, TIMER_A, match >> 16);
    TimerMatchSet(TIMER3_BASE, TIMER_A, match & 0xffffu);
}

static void configure_servo(void)
{
    servo_ticks_per_us = SysCtlClockGet() / 1000000u;
    servo_reload = SERVO_PERIOD_US * servo_ticks_per_us - 1u;

    enable_peripheral(SYSCTL_PERIPH_TIMER3);
    TimerConfigure(TIMER3_BASE, TIMER_CFG_SPLIT_PAIR | TIMER_CFG_A_PWM |
                                TIMER_CFG_B_ONE_SHOT);
    TimerControlLevel(TIMER3_BASE, TIMER_A, false);
    /* Start high on reload and apply position changes at the frame boundary. */
    HWREG(TIMER3_BASE + TIMER_O_TAMR) |= TIMER_TAMR_TAPLO | TIMER_TAMR_TAMRSU;
    TimerPrescaleSet(TIMER3_BASE, TIMER_A, servo_reload >> 16);
    TimerLoadSet(TIMER3_BASE, TIMER_A, servo_reload & 0xffffu);
    servo_set_pulse(SERVO_CENTER_US);
    GPIOPinConfigure(GPIO_PB2_T3CCP0);  /* PB2, J2.02, SG90 signal. */
    GPIOPinTypeTimer(GPIO_PORTB_BASE, GPIO_PIN_2);
    TimerEnable(TIMER3_BASE, TIMER_A);
}

void Board_Init(void)
{
    unsigned i;

    SysCtlClockSet(SYSCTL_SYSDIV_2_5 | SYSCTL_USE_PLL |
                   SYSCTL_XTAL_16MHZ | SYSCTL_OSC_MAIN);
    enable_peripheral(SYSCTL_PERIPH_GPIOA);
    enable_peripheral(SYSCTL_PERIPH_GPIOB);
    enable_peripheral(SYSCTL_PERIPH_GPIOE);
    enable_peripheral(SYSCTL_PERIPH_GPIOF);

    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = GPIO_LOCK_KEY;
    HWREG(GPIO_PORTF_BASE + GPIO_O_CR) |= SW2_PIN;
    GPIOPinTypeGPIOInput(GPIO_PORTF_BASE, SW1_PIN | SW2_PIN);
    GPIOPadConfigSet(GPIO_PORTF_BASE, SW1_PIN | SW2_PIN,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = 0;

    GPIOPinWrite(GPIO_PORTF_BASE, GREEN_PIN, 0);
    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GREEN_PIN);
    GPIOPinTypeGPIOInput(GPIO_PORTE_BASE, TOUCH_PIN);
    GPIOPadConfigSet(GPIO_PORTE_BASE, TOUCH_PIN,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPD);
    GPIOPinWrite(GPIO_PORTE_BASE, BUZZER_PIN, 0);
    GPIOPinTypeGPIOOutput(GPIO_PORTE_BASE, BUZZER_PIN);

    for (i = 0; i < DIRECTION_COUNT; ++i) {
        direction_idle[i] = configure_panel_button(direction_buttons[i].port,
                                                  direction_buttons[i].pin);
    }
    ok_idle = configure_panel_button(GPIO_PORTA_BASE, GPIO_PIN_7);  /* White, J1.10. */
    configure_voice_serial();
    configure_servo();

    sw1.blocked = true;
    sw2.blocked = true;
    touch.blocked = true;
    SysTickPeriodSet(SysCtlClockGet() / 1000u);
    SysTickIntEnable();
    SysTickEnable();
    (void)IntMasterEnable();
}

void Board_TickISR(void)
{
    unsigned i;
    uint32_t now = ++ticks_ms;
    uint32_t pins = (uint32_t)GPIOPinRead(GPIO_PORTF_BASE, SW1_PIN | SW2_PIN);
    bool sw1_down = (pins & SW1_PIN) == 0;
    bool sw2_down = (pins & SW2_PIN) == 0;
    bool ok_down = read_high(GPIO_PORTA_BASE, GPIO_PIN_7) != ok_idle;

    sample_button(&sw1, sw1_down, true, now);
    sample_button(&sw2, sw2_down, false, now);
    sample_button(&panel_ok, ok_down, false, now);
    for (i = 0; i < DIRECTION_COUNT; ++i) {
        const PanelButton *button = &direction_buttons[i];
        bool down = read_high(button->port, button->pin) != direction_idle[i];

        if (button_edge(&panel_directions[i], down, now) && down) {
            push(button->press, now);
        }
    }
    keys_released = !sw1_down && !sw2_down && !ok_down &&
                    !sw1.stable && !sw2.stable && !panel_ok.stable &&
                    !sw1.blocked && !sw2.blocked && !panel_ok.blocked;

    if (++touch_sample_count == TOUCH_SAMPLE_MS) {
        touch_sample_count = 0;
        sample_touch(now);
    }
    if (buzzer_on && (uint32_t)(now - beep_started) >= BUZZ_MS) {
        GPIOPinWrite(GPIO_PORTE_BASE, BUZZER_PIN, 0);
        buzzer_on = false;
    }
}

uint32_t Board_NowMs(void)
{
    return ticks_ms;
}

bool Board_PopInput(InputEvent *event)
{
    uint8_t current = tail;

    if (queue_overflow) {
        Board_FlushInputs();
        return false;
    }
    if (current == head) {
        return false;
    }
    event->kind = queue[current].kind;
    event->at_ms = queue[current].at_ms;
    tail = (uint8_t)((current + 1u) % QUEUE_SIZE);
    return true;
}

bool Board_KeysReleased(void)
{
    return keys_released;
}

void Board_FlushInputs(void)
{
    unsigned i;
    bool was_disabled = IntMasterDisable();

    tail = head;
    queue_overflow = false;
    sw1.blocked = true;
    sw2.blocked = true;
    panel_ok.blocked = true;
    for (i = 0; i < DIRECTION_COUNT; ++i) {
        panel_directions[i].blocked = true;
    }
    touch.blocked = true;
    keys_released = false;
    if (!was_disabled) {
        (void)IntMasterEnable();
    }
}

void Board_UpdateServo(uint32_t now)
{
    if (servo_next_position < SERVO_POSITION_COUNT &&
        (uint32_t)(now - servo_step_at) >= SERVO_STEP_MS) {
        servo_set_pulse(servo_wag_us[servo_next_position++]);
        servo_step_at = now;
    }
}

void Board_CelebrateWin(const char *game)
{
    const char *prefix = "WIN ";

    servo_set_pulse(servo_wag_us[0]);
    servo_next_position = 1;
    servo_step_at = Board_NowMs();

    while (*prefix != '\0') {
        UARTCharPut(UART4_BASE, *prefix++);
    }
    while (*game != '\0') {
        UARTCharPut(UART4_BASE, *game++);
    }
    UARTCharPut(UART4_BASE, '\n');
}

void Board_SetGameLed(bool on)
{
    GPIOPinWrite(GPIO_PORTF_BASE, GREEN_PIN, on ? GREEN_PIN : 0);
}

void Board_Beep(void)
{
    bool was_disabled = IntMasterDisable();

    beep_started = ticks_ms;
    GPIOPinWrite(GPIO_PORTE_BASE, BUZZER_PIN, BUZZER_PIN);
    buzzer_on = true;
    if (!was_disabled) {
        (void)IntMasterEnable();
    }
}
