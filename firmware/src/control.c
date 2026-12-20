#include "control.h"

#include <string.h>

#define FULL_SPEED  1000
#define MA_MS_PER_MAH  3600000u

typedef struct {
    uint8_t channel;         /* 1 = CH1 */
    uint16_t jam_limit_ma;
    bool reverse;
} motor_settings_t;

static const motor_settings_t motor_settings[MOTOR_COUNT] = {
    [BUCKET]      = { CHANNEL_BUCKET,      JAM_LIMIT_MA_BUCKET,      REVERSE_BUCKET },
    [STICK]       = { CHANNEL_STICK,       JAM_LIMIT_MA_STICK,       REVERSE_STICK },
    [THUMB]       = { CHANNEL_THUMB,       JAM_LIMIT_MA_THUMB,       REVERSE_THUMB },
    [BOOM]        = { CHANNEL_BOOM,        JAM_LIMIT_MA_BOOM,        REVERSE_BOOM },
    [SWING]       = { CHANNEL_SWING,       JAM_LIMIT_MA_SWING,       REVERSE_SWING },
    [RIGHT_TRACK] = { CHANNEL_RIGHT_TRACK, JAM_LIMIT_MA_RIGHT_TRACK, REVERSE_RIGHT_TRACK },
    [LEFT_TRACK]  = { CHANNEL_LEFT_TRACK,  JAM_LIMIT_MA_LEFT_TRACK,  REVERSE_LEFT_TRACK },
};

void control_init(control_t *control)
{
    memset(control, 0, sizeof *control);
}

/* ---- Helpers ---- */

static int16_t read_channel(const control_inputs_t *in, int channel)
{
    return in->channels[channel - 1];
}

/*
 * Returns true once the condition has lasted for limit_ms. Time with the condition counts up, time
 * without it counts down again. So a signal that flickers is still noticed, only a bit later.
 */
static bool lasted(uint32_t *counted_ms, bool condition, uint32_t elapsed_ms, uint32_t limit_ms)
{
    if (condition) {
        *counted_ms += elapsed_ms;
    } else {
        *counted_ms -= *counted_ms < elapsed_ms ? *counted_ms : elapsed_ms;
    }
    if (*counted_ms > limit_ms) {
        *counted_ms = limit_ms;
    }
    return *counted_ms == limit_ms;
}

/* True during the first on_ms of every period_ms */
static bool blink(uint32_t now_ms, uint32_t on_ms, uint32_t period_ms)
{
    return now_ms % period_ms < on_ms;
}

/* ---- Radio link ---- */

static void update_link(control_t *control, const control_inputs_t *in)
{
    if (in->new_channels) {
        control->last_channels_ms = in->now_ms;
        control->linked = true;
        control->was_ever_linked = true;
    }

    bool timed_out = in->now_ms - control->last_channels_ms > SIGNAL_LOST_MS;
    if (timed_out || in->receiver_says_link_dead) {
        control->linked = false;
    }
}

/* ---- Battery ---- */

static void update_battery(control_t *control, const control_inputs_t *in, uint32_t elapsed_ms)
{
    /* A dead sensor must not stop the machine, so without a measurement nothing is decided */
    if (!in->battery_known) {
        control->battery_absent = false;
        control->absent_ms = 0;
        control->removed_ms = 0;
        return;
    }

    bool present = in->battery_mv >= BATTERY_PRESENT_MV;
    bool below_low = present && in->battery_mv < BATTERY_LOW_MV;
    bool below_empty = present && in->battery_mv < BATTERY_EMPTY_MV;

    control->battery_absent = lasted(&control->absent_ms, !present, elapsed_ms, BATTERY_ABSENT_TIME_MS);

    if (lasted(&control->low_ms, below_low, elapsed_ms, BATTERY_LOW_TIME_MS)) {
        control->battery_low = true;
    }
    if (lasted(&control->empty_ms, below_empty, elapsed_ms, BATTERY_EMPTY_TIME_MS)) {
        control->battery_empty = true;
    }
    if (lasted(&control->removed_ms, !present, elapsed_ms, BATTERY_REMOVED_TIME_MS)) {
        control->battery_low = false;
        control->battery_empty = false;
    }

    if (in->battery_ma > 0) {
        control->used_ma_ms += (uint64_t)in->battery_ma * elapsed_ms;
    }
}

uint32_t control_used_mah(const control_t *control)
{
    return (uint32_t)(control->used_ma_ms / MA_MS_PER_MAH);
}

/* Rough charge left in a 3S LiPo, read from a voltage curve with straight lines between points */
uint8_t battery_percent(uint32_t millivolts)
{
    static const struct {
        uint32_t millivolts;
        uint32_t percent;
    } curve[] = {
        {  9900,   0 },
        { 10500,   5 },
        { 11040,  15 },
        { 11250,  30 },
        { 11460,  50 },
        { 11850,  70 },
        { 12240,  85 },
        { 12600, 100 },
    };
    const unsigned points = sizeof curve / sizeof curve[0];

    if (millivolts <= curve[0].millivolts) {
        return 0;
    }
    for (unsigned i = 1; i < points; i++) {
        if (millivolts < curve[i].millivolts) {
            uint32_t above_point = millivolts - curve[i - 1].millivolts;
            uint32_t mv_between = curve[i].millivolts - curve[i - 1].millivolts;
            uint32_t percent_between = curve[i].percent - curve[i - 1].percent;
            return (uint8_t)(curve[i - 1].percent + above_point * percent_between / mv_between);
        }
    }
    return 100;
}

/* ---- Motor driver faults ---- */

/* All seven drivers share one fault line, so a fault stops everything for a moment */
static void update_fault(control_t *control, const control_inputs_t *in, uint32_t elapsed_ms)
{
    uint32_t awake_for_ms = in->now_ms - control->drivers_woke_ms;
    bool line_is_reliable = control->out.drivers_awake && awake_for_ms >= FAULT_IGNORE_MS;
    bool fault_seen = line_is_reliable && in->driver_fault;

    /* On a short circuit a driver retries every 2 ms, so the line may flicker */
    if (lasted(&control->fault_ms, fault_seen, elapsed_ms, FAULT_CONFIRM_MS)) {
        control->faulted = true;
        control->fault_ends_ms = in->now_ms + FAULT_PAUSE_MS;
        return;
    }

    /* The signed difference stays correct when the millisecond counter wraps around */
    bool pause_is_over = (int32_t)(in->now_ms - control->fault_ends_ms) >= 0;
    if (pause_is_over) {
        control->faulted = false;
    }
}

/* ---- Motors ---- */

/* Removes the deadband but keeps the full range: just outside it is slow, full stick is full speed */
static int16_t stick_to_speed(int16_t stick)
{
    int32_t distance = stick < 0 ? -stick : stick;

    if (distance <= DEADBAND) {
        return 0;
    }
    int32_t speed = (distance - DEADBAND) * FULL_SPEED / (FULL_SPEED - DEADBAND);
    return (int16_t)(stick < 0 ? -speed : speed);
}

/* Moves one step from the current speed towards the target, and always stops at 0 when reversing */
static int16_t ramp_speed(int16_t current, int16_t target, uint32_t elapsed_ms)
{
    int32_t max_step = (int32_t)(FULL_SPEED * elapsed_ms / RAMP_MS);
    int32_t next = target;

    if (target > current + max_step) {
        next = current + max_step;
    } else if (target < current - max_step) {
        next = current - max_step;
    }

    bool reversing = (current > 0 && next < 0) || (current < 0 && next > 0);
    return reversing ? 0 : (int16_t)next;
}

/* Returns true at the moment the motor has been over its current limit for too long */
static bool just_jammed(motor_state_t *motor, int16_t speed, uint16_t current_ma, uint16_t limit_ma,
                        uint32_t elapsed_ms)
{
    if (speed == 0) {
        motor->over_limit_ms = 0;
        return false;
    }
    if (!lasted(&motor->over_limit_ms, current_ma > limit_ma, elapsed_ms, JAM_TIME_MS)) {
        return false;
    }
    motor->over_limit_ms = 0;
    return true;
}

static void update_motor(control_t *control, const control_inputs_t *in, motor_id_t id,
                         uint32_t elapsed_ms)
{
    const motor_settings_t *settings = &motor_settings[id];
    motor_state_t *motor = &control->motors[id];
    int16_t speed = control->out.motor_speed[id];

    int16_t target = stick_to_speed(read_channel(in, settings->channel));
    if (settings->reverse) {
        target = (int16_t)-target;
    }

    if (target == 0) {
        motor->seen_neutral = true;
        motor->jammed_direction = 0;
    }
    if (!motor->seen_neutral) {
        target = 0;     /* the stick was already pushed at power-up or when the signal came back */
    }

    if (just_jammed(motor, speed, in->motor_ma[id], settings->jam_limit_ma, elapsed_ms)) {
        motor->jammed_direction = speed > 0 ? 1 : -1;
        speed = 0;
    }
    if (target * motor->jammed_direction > 0) {
        target = 0;     /* blocked this way, but the other way is free to back out */
    }

    control->out.motor_speed[id] = ramp_speed(speed, target, elapsed_ms);
}

/* The motors stop at once, and each stick must be centred before its motor may run again */
static void stop_all_motors(control_t *control)
{
    for (int id = 0; id < MOTOR_COUNT; id++) {
        control->out.motor_speed[id] = 0;
        control->motors[id].seen_neutral = false;
        control->motors[id].over_limit_ms = 0;
    }
}

static void update_motors(control_t *control, const control_inputs_t *in, uint32_t elapsed_ms)
{
    bool may_run = control->linked
                && !control->battery_empty
                && !control->battery_absent
                && !control->faulted
                && !in->hardware_failed;

    if (may_run && !control->out.drivers_awake) {
        control->drivers_woke_ms = in->now_ms;
    }
    control->out.drivers_awake = may_run;

    if (!may_run) {
        stop_all_motors(control);
        return;
    }
    for (int id = 0; id < MOTOR_COUNT; id++) {
        update_motor(control, in, (motor_id_t)id, elapsed_ms);
    }
}

/* ---- Coupler servo and work lights ---- */

static void update_servo_and_lights(control_t *control, const control_inputs_t *in)
{
    /* Both keep their last state when the signal is lost, so an attachment is not dropped */
    if (!control->linked) {
        return;
    }

    int32_t stick = read_channel(in, CHANNEL_COUPLER);
    int32_t range_us = SERVO_MAX_US - SERVO_MIN_US;
    control->out.servo_us = (uint16_t)(SERVO_MIN_US + (stick + 1000) * range_us / 2000);

    control->out.lights_on = read_channel(in, CHANNEL_LIGHTS) > 500;
}

/* ---- Status LED and buzzer ---- */

static bool any_motor_jammed(const control_t *control)
{
    if (!control->out.drivers_awake) {
        return false;
    }
    for (int id = 0; id < MOTOR_COUNT; id++) {
        if (control->motors[id].jammed_direction != 0) {
            return true;
        }
    }
    return false;
}

/* The most serious problem wins */
static led_color_t choose_led(const control_t *control, const control_inputs_t *in)
{
    if (control->faulted || in->hardware_failed) {
        return LED_RED;
    }
    if (any_motor_jammed(control)) {
        return LED_PURPLE;
    }
    if (!control->linked) {
        return blink(in->now_ms, 500, 1000) ? LED_BLUE : LED_OFF;
    }
    if (control->battery_empty || control->battery_absent) {
        return blink(in->now_ms, 200, 400) ? LED_YELLOW : LED_OFF;
    }
    if (control->battery_low || !in->battery_known) {
        return LED_YELLOW;
    }
    return LED_GREEN;
}

static bool choose_buzzer(const control_t *control, const control_inputs_t *in)
{
    if (control->faulted) {
        return blink(in->now_ms, 250, 500);
    }
    if (any_motor_jammed(control)) {
        return blink(in->now_ms, 100, 500);
    }
    if (control->battery_empty) {
        return blink(in->now_ms, 200, 400);
    }
    if (!control->linked && control->was_ever_linked) {
        return blink(in->now_ms, 100, 1000);
    }
    if (control->battery_low) {
        return blink(in->now_ms, 200, 2000);
    }
    return false;
}

/* ---- One update, in order: what do we know, what may move, what do we show ---- */

static uint32_t time_since_last_update(control_t *control, uint32_t now_ms)
{
    uint32_t elapsed_ms = control->started ? now_ms - control->last_update_ms : 1;

    control->started = true;
    control->last_update_ms = now_ms;
    return elapsed_ms > 100 ? 100 : elapsed_ms;
}

void control_update(control_t *control, const control_inputs_t *in)
{
    uint32_t elapsed_ms = time_since_last_update(control, in->now_ms);

    update_link(control, in);
    update_battery(control, in, elapsed_ms);
    update_fault(control, in, elapsed_ms);

    update_motors(control, in, elapsed_ms);
    update_servo_and_lights(control, in);

    control->out.led = choose_led(control, in);
    control->out.buzzer_on = choose_buzzer(control, in);
}
