#include "battery_sensor.h"

#include "board.h"
#include "pins.h"
#include "stm32g431xx.h"

#define INA219_ADDRESS  0x40

#define REGISTER_CONFIG         0
#define REGISTER_SHUNT_VOLTAGE  1
#define REGISTER_BUS_VOLTAGE    2

/* 32 V range, 80 mV shunt range, average of 8 samples, measure all the time */
#define CONFIG_VALUE  0x2DDF

/* One shunt step is 10 uV. Across our 2 mOhm shunt that is 5 mA. */
#define MA_PER_SHUNT_STEP  5
#define MV_PER_BUS_STEP    4

#define STEP_TIMEOUT_MS      5     /* a whole transfer takes less than 1 ms */
#define RETRY_AFTER_MS       100
#define WAIT_AFTER_CONFIG_MS 20    /* the first average must be ready */
#define TIME_BETWEEN_READS_MS 10
#define READING_VALID_MS     500

/*
 * Order of events: the configuration is written once, then the shunt and bus voltages are read in
 * turn. Reading takes two transfers: first tell the INA219 which register, then fetch its value.
 */
typedef enum {
    WAITING,
    WRITING_CONFIG,
    CHOOSING_REGISTER,
    FETCHING_VALUE,
} step_t;

static step_t step;
static uint32_t step_started_ms;
static uint32_t next_transfer_ms;
static bool configured;
static uint8_t next_register = REGISTER_SHUNT_VOLTAGE;

static uint8_t bytes[3];            /* bytes of the current transfer */
static uint8_t position;

static int16_t shunt_steps;

static bool have_reading;
static uint32_t reading_taken_ms;
static uint32_t battery_mv;
static int32_t battery_ma;

/* ---- I2C ---- */

static void start_transfer(uint32_t byte_count, uint32_t options)
{
    position = 0;
    I2C1->CR2 = INA219_ADDRESS << 1
              | byte_count << I2C_CR2_NBYTES_Pos
              | options
              | I2C_CR2_START;
}

/* A transfer that broke off halfway can leave the INA219 holding the data line low.
   Nine clock pulses by hand make it let go. */
static void free_the_bus(void)
{
    pin_set_high(I2C_SCL);
    pin_make_output(I2C_SCL);
    for (int pulse = 0; pulse < 9; pulse++) {
        pin_set_low(I2C_SCL);
        board_wait_us(5);
        pin_set_high(I2C_SCL);
        board_wait_us(5);
    }
}

static void restart_i2c(void)
{
    I2C1->CR1 = 0;                  /* off; this also clears all its flags */
    free_the_bus();
    pin_connect(I2C_SCL, 4);
    I2C1->TIMINGR = 0x30420F13;     /* 100 kHz from 16 MHz, value from ST's reference manual */
    I2C1->CR1 = I2C_CR1_PE;
    step = WAITING;
}

void battery_sensor_start(void)
{
    /* I2C lines are only ever pulled low; resistors on the board pull them high */
    pin_make_open_drain(I2C_SCL);
    pin_make_open_drain(I2C_SDA);
    pin_connect(I2C_SDA, 4);
    restart_i2c();
}

/* ---- The steps ---- */

static bool transfer_failed(uint32_t status, uint32_t now_ms)
{
    if (step == WAITING) {
        return false;
    }
    bool error = (status & (I2C_ISR_NACKF | I2C_ISR_BERR | I2C_ISR_ARLO)) != 0;
    bool too_slow = now_ms - step_started_ms > STEP_TIMEOUT_MS;
    return error || too_slow;
}

static void start_over(uint32_t now_ms)
{
    restart_i2c();
    configured = false;             /* the INA219 may have lost power */
    next_register = REGISTER_SHUNT_VOLTAGE;
    next_transfer_ms = now_ms + RETRY_AFTER_MS;
}

static void begin_next_transfer(uint32_t now_ms)
{
    bool due = (int32_t)(now_ms - next_transfer_ms) >= 0;
    if (!due) {
        return;
    }
    step_started_ms = now_ms;

    if (!configured) {
        bytes[0] = REGISTER_CONFIG;
        bytes[1] = CONFIG_VALUE >> 8;
        bytes[2] = CONFIG_VALUE & 0xFF;
        start_transfer(3, I2C_CR2_AUTOEND);
        step = WRITING_CONFIG;
    } else {
        bytes[0] = next_register;
        start_transfer(1, 0);
        step = CHOOSING_REGISTER;
    }
}

static void send_next_byte(void)
{
    if (position < sizeof bytes) {
        I2C1->TXDR = bytes[position];
        position++;
    }
}

static void continue_config(uint32_t status, uint32_t now_ms)
{
    if (status & I2C_ISR_TXIS) {
        send_next_byte();
    } else if (status & I2C_ISR_STOPF) {
        I2C1->ICR = I2C_ICR_STOPCF;
        configured = true;
        next_transfer_ms = now_ms + WAIT_AFTER_CONFIG_MS;
        step = WAITING;
    }
}

static void continue_choosing(uint32_t status)
{
    if (status & I2C_ISR_TXIS) {
        send_next_byte();
    } else if (status & I2C_ISR_TC) {
        start_transfer(2, I2C_CR2_RD_WRN | I2C_CR2_AUTOEND);
        step = FETCHING_VALUE;
    }
}

static void use_value(uint16_t value, uint32_t now_ms)
{
    if (next_register == REGISTER_SHUNT_VOLTAGE) {
        shunt_steps = (int16_t)value;
        next_register = REGISTER_BUS_VOLTAGE;
        next_transfer_ms = now_ms;
        return;
    }

    battery_ma = shunt_steps * MA_PER_SHUNT_STEP;
    battery_mv = (uint32_t)(value >> 3) * MV_PER_BUS_STEP;   /* the lowest 3 bits are flags */
    reading_taken_ms = now_ms;
    have_reading = true;

    next_register = REGISTER_SHUNT_VOLTAGE;
    next_transfer_ms = now_ms + TIME_BETWEEN_READS_MS;
}

static void continue_fetching(uint32_t status, uint32_t now_ms)
{
    if ((status & I2C_ISR_RXNE) && position < 2) {
        bytes[position] = (uint8_t)I2C1->RXDR;
        position++;
    } else if (status & I2C_ISR_STOPF) {
        I2C1->ICR = I2C_ICR_STOPCF;
        step = WAITING;
        use_value((uint16_t)(bytes[0] << 8 | bytes[1]), now_ms);
    }
}

void battery_sensor_poll(void)
{
    uint32_t status = I2C1->ISR;
    uint32_t now_ms = board_milliseconds();

    if (transfer_failed(status, now_ms)) {
        start_over(now_ms);
        return;
    }

    switch (step) {
    case WAITING:
        begin_next_transfer(now_ms);
        break;
    case WRITING_CONFIG:
        continue_config(status, now_ms);
        break;
    case CHOOSING_REGISTER:
        continue_choosing(status);
        break;
    case FETCHING_VALUE:
        continue_fetching(status, now_ms);
        break;
    }
}

bool battery_sensor_read(uint32_t *millivolts, int32_t *milliamps)
{
    *millivolts = battery_mv;
    *milliamps = battery_ma;
    return have_reading && board_milliseconds() - reading_taken_ms < READING_VALID_MS;
}
