/*
 * All decisions: which motor may run, how fast, and what the lights and buzzer say.
 *
 * Call control_update() once per millisecond with the latest inputs, then apply the outputs.
 * No hardware access in here, so it is tested on a PC.
 */
#ifndef CONTROL_H
#define CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"

typedef struct {
    uint32_t now_ms;

    const int16_t *channels;        /* 16 channels, -1000 to 1000 */
    bool new_channels;              /* stick data arrived since the last update */
    bool receiver_says_link_dead;   /* the receiver reports 0 % link quality */

    uint16_t motor_ma[MOTOR_COUNT];

    bool battery_known;             /* the battery sensor answered recently */
    uint32_t battery_mv;
    int32_t battery_ma;

    bool driver_fault;              /* a motor driver reports a problem */
    bool hardware_failed;           /* something on the chip did not start */
} control_inputs_t;

typedef enum {
    LED_OFF    = 0,
    LED_RED    = 1,
    LED_GREEN  = 2,
    LED_BLUE   = 4,
    LED_YELLOW = LED_RED | LED_GREEN,
    LED_PURPLE = LED_RED | LED_BLUE,
} led_color_t;

typedef struct {
    bool drivers_awake;
    int16_t motor_speed[MOTOR_COUNT];   /* -1000 to 1000 */
    uint16_t servo_us;                  /* pulse width, 0 means no pulses */
    bool lights_on;
    bool buzzer_on;
    led_color_t led;
} control_outputs_t;

typedef struct {
    bool seen_neutral;       /* the stick was centred since the motors were last stopped */
    int8_t jammed_direction; /* 1 or -1 while that direction is blocked, otherwise 0 */
    uint32_t over_limit_ms;  /* how long the current has been too high */
} motor_state_t;

typedef struct {
    control_outputs_t out;

    motor_state_t motors[MOTOR_COUNT];

    bool linked;
    bool was_ever_linked;
    uint32_t last_channels_ms;

    bool battery_low;        /* these two stay set until the next power-up: a tired battery */
    bool battery_empty;      /* recovers as soon as it rests, but it is still tired */
    bool battery_absent;
    uint32_t low_ms;
    uint32_t empty_ms;
    uint32_t absent_ms;
    uint32_t removed_ms;
    uint64_t used_ma_ms;     /* charge used, in milliamps x milliseconds */

    bool faulted;
    uint32_t fault_ends_ms;
    uint32_t drivers_woke_ms;
    uint32_t fault_ms;

    bool started;
    uint32_t last_update_ms;
} control_t;

void control_init(control_t *control);
void control_update(control_t *control, const control_inputs_t *in);

uint32_t control_used_mah(const control_t *control);
uint8_t battery_percent(uint32_t millivolts);

#endif
