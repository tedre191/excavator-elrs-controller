#include "motors.h"

#include "board.h"
#include "pins.h"
#include "stm32g431xx.h"

#define PWM_HZ      20000u                  /* above hearing */
#define PWM_STEPS   (CLOCK_HZ / PWM_HZ)     /* 800 */
#define FULL_SPEED  1000

typedef struct {
    volatile uint32_t *on_time;             /* timer register: 0 is off, PWM_STEPS is always on */
    GPIO_TypeDef *direction_port;
    unsigned direction_pin;
} motor_output_t;

static const motor_output_t outputs[MOTOR_COUNT] = {
    [BUCKET]      = { &TIM1->CCR1,  BUCKET_DIR },
    [STICK]       = { &TIM1->CCR2,  STICK_DIR },
    [THUMB]       = { &TIM15->CCR2, THUMB_DIR },
    [BOOM]        = { &TIM8->CCR1,  BOOM_DIR },
    [SWING]       = { &TIM8->CCR2,  SWING_DIR },
    [RIGHT_TRACK] = { &TIM8->CCR3,  RTRACK_DIR },
    [LEFT_TRACK]  = { &TIM8->CCR4,  LTRACK_DIR },
};

static void start_pwm_timer(TIM_TypeDef *timer, uint32_t enabled_channels)
{
    const uint32_t pwm_mode = 6;

    timer->PSC = 0;
    timer->ARR = PWM_STEPS - 1;
    timer->CCMR1 = pwm_mode << TIM_CCMR1_OC1M_Pos | TIM_CCMR1_OC1PE
                 | pwm_mode << TIM_CCMR1_OC2M_Pos | TIM_CCMR1_OC2PE;
    if (timer == TIM8) {                    /* the only one that uses channels 3 and 4 */
        timer->CCMR2 = pwm_mode << TIM_CCMR2_OC3M_Pos | TIM_CCMR2_OC3PE
                     | pwm_mode << TIM_CCMR2_OC4M_Pos | TIM_CCMR2_OC4PE;
    }
    timer->CCER = enabled_channels;
    timer->EGR = TIM_EGR_UG;                /* load the settings, with every on-time at 0 */
    timer->BDTR = TIM_BDTR_MOE;             /* these timers have a main output switch */
    timer->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
}

void motors_start(void)
{
    /* Set the level first: the drivers must never wake up by accident */
    motors_set_awake(false);
    pin_make_output(MOT_nSLEEP);
    pin_make_input(MOT_nFAULT);

    for (int id = 0; id < MOTOR_COUNT; id++) {
        pin_make_output(outputs[id].direction_port, outputs[id].direction_pin);
    }

    start_pwm_timer(TIM1, TIM_CCER_CC1E | TIM_CCER_CC2E);
    start_pwm_timer(TIM8, TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E);
    start_pwm_timer(TIM15, TIM_CCER_CC2E);

    pin_connect(BUCKET_PWM, 6);             /* timer 1 channel 1 */
    pin_connect(STICK_PWM, 6);              /* timer 1 channel 2 */
    pin_connect(THUMB_PWM, 1);              /* timer 15 channel 2 */
    pin_connect(BOOM_PWM, 4);               /* timer 8 channel 1 */
    pin_connect(SWING_PWM, 4);              /* timer 8 channel 2 */
    pin_connect(RTRACK_PWM, 4);             /* timer 8 channel 3 */
    pin_connect(LTRACK_PWM, 4);             /* timer 8 channel 4 */
}

void motors_set_awake(bool awake)
{
    pin_write(MOT_nSLEEP, awake);
}

void motors_set_speed(motor_id_t id, int16_t speed)
{
    const motor_output_t *output = &outputs[id];
    uint32_t magnitude = (uint32_t)(speed < 0 ? -speed : speed);

    if (magnitude > FULL_SPEED) {
        magnitude = FULL_SPEED;
    }
    if (speed != 0) {                       /* at 0 the direction stays as it was */
        pin_write(output->direction_port, output->direction_pin, speed > 0);
    }
    *output->on_time = magnitude * PWM_STEPS / FULL_SPEED;
}

bool motors_have_fault(void)
{
    return !pin_is_high(MOT_nFAULT);
}
