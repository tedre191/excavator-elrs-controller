#include "motor_current.h"

#include "board.h"
#include "pins.h"
#include "stm32g431xx.h"

#define ADC_FULL_SCALE     4095u   /* reading at 3.3 V */
#define MA_AT_FULL_SCALE   3000u   /* the drivers give 1.1 V per amp */
#define MAX_WAIT_PASSES    20000u  /* several milliseconds, far longer than the ADC needs */

/* ADC input of each ISENSE pin, from the ST datasheet DS12589, table 12 */
static const uint8_t adc_input[MOTOR_COUNT] = {
    [BUCKET]      = 6,
    [STICK]       = 7,
    [THUMB]       = 8,
    [BOOM]        = 9,
    [SWING]       = 1,
    [RIGHT_TRACK] = 2,
    [LEFT_TRACK]  = 3,
};

/* The motors are measured one after another, all the time. The readings are not timed to the PWM,
   so single ones jump around; the average is what counts. */
static struct {
    uint32_t sum;
    uint32_t count;
    uint16_t last_average_ma;
} readings[MOTOR_COUNT];

static int measuring;              /* the motor being measured now */

static void start_measurement(void)
{
    ADC1->SQR1 = (uint32_t)adc_input[measuring] << ADC_SQR1_SQ1_Pos;
    ADC1->CR |= ADC_CR_ADSTART;
}

static bool wait_until_calibrated(void)
{
    for (uint32_t pass = 0; pass < MAX_WAIT_PASSES; pass++) {
        if (!(ADC1->CR & ADC_CR_ADCAL)) {
            return true;
        }
    }
    return false;
}

static bool wait_until_ready(void)
{
    for (uint32_t pass = 0; pass < MAX_WAIT_PASSES; pass++) {
        if (ADC1->ISR & ADC_ISR_ADRDY) {
            return true;
        }
    }
    return false;
}

static void set_sampling_time(void)
{
    const uint32_t cycles_92_5 = 5;
    uint32_t setting = 0;

    for (int input = 0; input < 10; input++) {
        setting |= cycles_92_5 << (input * 3);
    }
    ADC1->SMPR1 = setting;
}

bool motor_current_start(void)
{
    pin_make_analog(BUCKET_ISENSE);
    pin_make_analog(STICK_ISENSE);
    pin_make_analog(THUMB_ISENSE);
    pin_make_analog(BOOM_ISENSE);
    pin_make_analog(SWING_ISENSE);
    pin_make_analog(RTRACK_ISENSE);
    pin_make_analog(LTRACK_ISENSE);

    /* The order and the waits are prescribed by ST */
    ADC12_COMMON->CCR = 1u << ADC_CCR_CKMODE_Pos;   /* run from the 16 MHz clock */
    ADC1->CR = 0;                                   /* leave deep power-down */
    ADC1->CR = ADC_CR_ADVREGEN;
    board_wait_us(50);

    ADC1->CR |= ADC_CR_ADCAL;
    if (!wait_until_calibrated()) {
        return false;
    }
    board_wait_us(5);

    ADC1->ISR = ADC_ISR_ADRDY;                      /* writing 1 clears it */
    ADC1->CR |= ADC_CR_ADEN;
    if (!wait_until_ready()) {
        return false;
    }

    ADC1->CFGR |= ADC_CFGR_OVRMOD;                  /* a new result replaces an unread one */
    set_sampling_time();
    start_measurement();
    return true;
}

void motor_current_poll(void)
{
    bool finished = (ADC1->ISR & ADC_ISR_EOC) != 0;
    if (!finished) {
        return;
    }

    readings[measuring].sum += ADC1->DR;            /* reading DR also clears the finished flag */
    readings[measuring].count++;

    measuring = (measuring + 1) % MOTOR_COUNT;
    start_measurement();
}

uint16_t motor_current_read_ma(motor_id_t id)
{
    if (readings[id].count > 0) {
        uint32_t average = readings[id].sum / readings[id].count;
        readings[id].last_average_ma = (uint16_t)(average * MA_AT_FULL_SCALE / ADC_FULL_SCALE);
        readings[id].sum = 0;
        readings[id].count = 0;
    }
    return readings[id].last_average_ma;
}
