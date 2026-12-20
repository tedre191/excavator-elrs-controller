#include "board.h"

#include "motors.h"
#include "pins.h"
#include "stm32g431xx.h"

#define SERVO_PERIOD_US  20000u   /* 50 pulses per second */

/* ---- Watchdog ---- */

void board_start_watchdog(void)
{
    /* These key values are fixed by ST */
    const uint32_t start = 0xCCCC;
    const uint32_t unlock_settings = 0x5555;

    IWDG->KR = start;
    IWDG->KR = unlock_settings;
    IWDG->PR = 3;      /* its own 32 kHz clock, divided by 32: one count per millisecond */
    IWDG->RLR = 100;
    board_feed_watchdog();
}

void board_feed_watchdog(void)
{
    IWDG->KR = 0xAAAA;
}

/* ---- Clocks ---- */

/* This is already the state after a normal reset. The USB bootloader may leave something else. */
static void select_internal_oscillator(void)
{
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
        /* if it never starts, the watchdog restarts the chip */
    }

    RCC->CFGR = RCC_CFGR_SW_HSI;   /* also clears all clock dividers */
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {
    }
}

void board_start_clocks(void)
{
    SCB->VTOR = FLASH_BASE;        /* our interrupt table, not the bootloader's */
    select_internal_oscillator();

    DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_IWDG_STOP;   /* a debugger may pause the program */

    /* Every part of the chip needs its clock switched on before use */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN
                  | RCC_AHB2ENR_GPIOBEN
                  | RCC_AHB2ENR_GPIOCEN
                  | RCC_AHB2ENR_GPIODEN
                  | RCC_AHB2ENR_ADC12EN;     /* motor current */
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM4EN     /* servo */
                   | RCC_APB1ENR1_USART3EN   /* receiver */
                   | RCC_APB1ENR1_I2C1EN;    /* battery sensor */
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN       /* motors */
                  | RCC_APB2ENR_TIM8EN
                  | RCC_APB2ENR_TIM15EN;
    (void)RCC->APB2ENR;            /* reading it back gives the clocks time to start */
}

/* ---- Time ---- */

static volatile uint32_t milliseconds;

void SysTick_Handler(void)
{
    milliseconds++;
}

void board_start_millisecond_counter(void)
{
    SysTick_Config(CLOCK_HZ / 1000);
}

uint32_t board_milliseconds(void)
{
    return milliseconds;
}

void board_wait_us(uint32_t microseconds)
{
    /* One pass takes at least 4 clock cycles, so 4 passes are at least 1 us at 16 MHz */
    for (volatile uint32_t passes = microseconds * 4; passes > 0; passes--) {
    }
}

/* ---- LED, buzzer, lights, servo ---- */

static void start_servo_timer(void)
{
    const uint32_t pwm_mode = 6;

    TIM4->PSC = CLOCK_HZ / 1000000 - 1;      /* count in microseconds */
    TIM4->ARR = SERVO_PERIOD_US - 1;
    TIM4->CCMR2 = pwm_mode << TIM_CCMR2_OC4M_Pos | TIM_CCMR2_OC4PE;
    TIM4->CCER = TIM_CCER_CC4E;
    TIM4->EGR = TIM_EGR_UG;                  /* load the settings, with a pulse width of 0 */
    TIM4->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;

    pin_connect(COUPLER_SERVO, 2);           /* timer 4 channel 4 */
}

void board_start_outputs(void)
{
    /* Set the levels first, so nothing flashes when the pins become outputs */
    board_set_led(LED_OFF);
    board_set_buzzer(false);
    board_set_lights(false);

    pin_make_output(LED_RED_PIN);
    pin_make_output(LED_GREEN_PIN);
    pin_make_output(LED_BLUE_PIN);
    pin_make_output(BUZZER);
    pin_make_output(LIGHTS);

    start_servo_timer();
}

void board_set_led(led_color_t color)
{
    /* A low pin lights the LED */
    pin_write(LED_RED_PIN, !(color & LED_RED));
    pin_write(LED_GREEN_PIN, !(color & LED_GREEN));
    pin_write(LED_BLUE_PIN, !(color & LED_BLUE));
}

void board_set_buzzer(bool on)
{
    pin_write(BUZZER, on);
}

void board_set_lights(bool on)
{
    pin_write(LIGHTS, on);
}

void board_set_servo(uint16_t pulse_us)
{
    TIM4->CCR4 = pulse_us;
}

/* ---- Crashes ---- */

/* The processor jumps here when the program does something impossible.
   Stop the motors at once, then wait for the watchdog to restart the chip. */
void HardFault_Handler(void)
{
    motors_set_awake(false);
    for (;;) {
    }
}

void NMI_Handler(void)
{
    HardFault_Handler();
}

void MemManage_Handler(void)
{
    HardFault_Handler();
}

void BusFault_Handler(void)
{
    HardFault_Handler();
}

void UsageFault_Handler(void)
{
    HardFault_Handler();
}
