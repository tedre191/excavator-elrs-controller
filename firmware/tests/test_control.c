#include <string.h>

#include "../src/control.h"
#include "check.h"

/* ---- A small pretend machine around control.c ---- */

static control_t control;
static control_inputs_t in;
static int16_t channels[16];
static bool radio_on;

static void power_up(void)
{
    memset(&in, 0, sizeof in);
    memset(channels, 0, sizeof channels);
    control_init(&control);
    in.channels = channels;
    in.battery_known = true;
    in.battery_mv = 11800;
    radio_on = true;
}

static void move_stick(int channel, int16_t position)
{
    channels[channel - 1] = position;
}

static int16_t speed(motor_id_t id)
{
    return control.out.motor_speed[id];
}

static bool all_stopped(void)
{
    for (int id = 0; id < MOTOR_COUNT; id++) {
        if (control.out.motor_speed[id] != 0) {
            return false;
        }
    }
    return true;
}

static void run_ms(int duration)
{
    for (int ms = 0; ms < duration; ms++) {
        int16_t before[MOTOR_COUNT];

        memcpy(before, control.out.motor_speed, sizeof before);
        in.now_ms++;
        in.new_channels = radio_on && in.now_ms % 20 == 0;
        control_update(&control, &in);

        /* These two must hold at every moment, whatever the test does */
        for (int id = 0; id < MOTOR_COUNT; id++) {
            bool reversed_without_stopping = before[id] * control.out.motor_speed[id] < 0;
            CHECK(!reversed_without_stopping);
            CHECK(control.out.drivers_awake || control.out.motor_speed[id] == 0);
        }
    }
}

/* Power up, connect, centre the sticks, then push the bucket stick */
static void power_up_and_run_bucket(void)
{
    power_up();
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(200);
    CHECK(speed(BUCKET) == 1000);
}

static void centre_and_push_bucket(void)
{
    move_stick(CHANNEL_BUCKET, 0);
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(200);
}

/* ---- Tests ---- */

static void test_nothing_moves_without_radio(void)
{
    power_up();
    radio_on = false;
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(2000);
    CHECK(all_stopped());
    CHECK(!control.out.drivers_awake);
    CHECK(control.out.servo_us == 0);
    CHECK(!control.out.buzzer_on);
}

static void test_held_stick_waits_for_neutral(void)
{
    power_up();
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(500);
    CHECK(speed(BUCKET) == 0);
    CHECK(control.out.drivers_awake);

    centre_and_push_bucket();
    CHECK(speed(BUCKET) == 1000);
    CHECK(control.out.led == LED_GREEN);
}

static void test_each_channel_moves_its_own_motor(void)
{
    const int channel_of[MOTOR_COUNT] = { 1, 2, 3, 4, 6, 7, 8 };

    for (int moved = 0; moved < MOTOR_COUNT; moved++) {
        power_up();
        run_ms(50);
        move_stick(channel_of[moved], -1000);
        run_ms(200);
        for (int id = 0; id < MOTOR_COUNT; id++) {
            CHECK(control.out.motor_speed[id] == (id == moved ? -1000 : 0));
        }
    }
}

static void test_radio_offsets_move_nothing(void)
{
    power_up();
    move_stick(CHANNEL_STICK, 40);
    move_stick(CHANNEL_THUMB, -20);
    move_stick(CHANNEL_RIGHT_TRACK, -20);
    move_stick(CHANNEL_LEFT_TRACK, 10);
    run_ms(500);
    CHECK(all_stopped());
}

static void test_reversal_takes_200_ms(void)
{
    power_up();
    run_ms(50);
    move_stick(CHANNEL_BOOM, 1000);
    run_ms(200);

    move_stick(CHANNEL_BOOM, -1000);
    run_ms(90);
    CHECK(speed(BOOM) > 0);
    run_ms(140);
    CHECK(speed(BOOM) == -1000);
}

static void test_signal_lost(void)
{
    power_up();
    move_stick(CHANNEL_COUPLER, 1000);
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(200);
    CHECK(control.out.servo_us == 2000);

    radio_on = false;
    run_ms(SIGNAL_LOST_MS + 25);
    move_stick(CHANNEL_COUPLER, -1000);
    run_ms(10);
    CHECK(all_stopped());
    CHECK(!control.out.drivers_awake);
    CHECK(control.out.servo_us == 2000);      /* the attachment is not dropped */

    move_stick(CHANNEL_COUPLER, 1000);
    radio_on = true;
    run_ms(300);
    CHECK(speed(BUCKET) == 0);                /* the stick is still pushed */
    centre_and_push_bucket();
    CHECK(speed(BUCKET) == 1000);

    in.receiver_says_link_dead = true;
    run_ms(1);
    CHECK(all_stopped());
}

static void test_jam(void)
{
    power_up();
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    move_stick(CHANNEL_STICK, 1000);
    run_ms(200);

    in.motor_ma[BUCKET] = 2000;
    run_ms(JAM_TIME_MS - 10);
    CHECK(speed(BUCKET) == 1000);
    run_ms(20);
    in.motor_ma[BUCKET] = 0;
    run_ms(300);
    CHECK(speed(BUCKET) == 0);
    CHECK(speed(STICK) == 1000);              /* only the jammed motor stops */
    CHECK(control.out.led == LED_PURPLE);

    move_stick(CHANNEL_BUCKET, -1000);        /* backing out works at once */
    run_ms(150);
    CHECK(speed(BUCKET) == -1000);

    move_stick(CHANNEL_BUCKET, 0);            /* neutral clears the jam */
    run_ms(150);
    CHECK(control.out.led == LED_GREEN);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(150);
    CHECK(speed(BUCKET) == 1000);
}

static void test_short_current_peaks_are_fine(void)
{
    power_up_and_run_bucket();
    in.motor_ma[BUCKET] = 2000;
    run_ms(300);
    in.motor_ma[BUCKET] = 0;
    run_ms(200);
    in.motor_ma[BUCKET] = 2000;
    run_ms(300);
    CHECK(speed(BUCKET) == 1000);
}

static void test_rippling_jam_is_noticed(void)
{
    power_up_and_run_bucket();
    for (int i = 0; i < 100; i++) {           /* over the limit four fifths of the time */
        in.motor_ma[BUCKET] = 2200;
        run_ms(8);
        in.motor_ma[BUCKET] = 1300;
        run_ms(2);
    }
    CHECK(speed(BUCKET) == 0);
}

static void test_battery(void)
{
    power_up_and_run_bucket();
    in.battery_mv = 9000;                     /* short dip */
    run_ms(1500);
    in.battery_mv = 11500;
    run_ms(100);
    CHECK(speed(BUCKET) == 1000);
    CHECK(!control.battery_low && !control.battery_empty);

    in.battery_mv = 10300;
    run_ms(2100);
    CHECK(control.battery_low);
    CHECK(speed(BUCKET) == 1000);
    CHECK(control.out.led == LED_YELLOW);

    in.battery_mv = 9800;
    run_ms(3100);
    CHECK(control.battery_empty);
    CHECK(all_stopped());
    CHECK(!control.out.drivers_awake);

    in.battery_mv = 11500;                    /* recovering does not restart the motors */
    run_ms(5000);
    centre_and_push_bucket();
    CHECK(all_stopped());
}

static void test_low_battery_warning_stays(void)
{
    power_up();
    in.battery_mv = 10300;
    run_ms(2100);
    in.battery_mv = 11500;                    /* it recovers at rest, but it is still nearly empty */
    run_ms(60000);
    CHECK(control.battery_low);
    CHECK(control.out.led == LED_YELLOW);

    in.battery_mv = 300;                      /* battery swapped while USB keeps the chip running */
    run_ms(2500);
    in.battery_mv = 12400;
    run_ms(500);
    CHECK(!control.battery_low);
    CHECK(control.out.led == LED_GREEN);
}

/* Digging in short strokes: the voltage peeks above the limit between them */
static void test_flickering_battery_is_noticed(void)
{
    power_up();
    for (int i = 0; i < 4; i++) {
        in.battery_mv = 9000;
        run_ms(1800);
        in.battery_mv = 10600;
        run_ms(200);
    }
    CHECK(control.battery_low);
    CHECK(control.battery_empty);
}

static void test_sensor_gap_is_not_an_empty_battery(void)
{
    power_up_and_run_bucket();
    in.battery_mv = 9500;
    run_ms(300);
    in.battery_known = false;
    run_ms(5000);
    in.battery_known = true;
    run_ms(100);
    CHECK(!control.battery_empty);
    CHECK(speed(BUCKET) == 1000);
}

static void test_no_battery_no_motors(void)
{
    power_up_and_run_bucket();
    in.battery_mv = 300;
    in.driver_fault = true;                   /* the drivers report that they have no power */
    run_ms(1500);
    CHECK(all_stopped());
    CHECK(!control.out.drivers_awake);
    for (int ms = 0; ms < 3000; ms++) {
        run_ms(1);
        CHECK(control.out.led != LED_RED);
        CHECK(!control.out.buzzer_on);
    }
    in.battery_mv = 12000;
    in.driver_fault = false;
    run_ms(500);
    centre_and_push_bucket();
    CHECK(speed(BUCKET) == 1000);
}

static void test_battery_sensor_silent(void)
{
    power_up();
    in.battery_known = false;
    in.battery_mv = 0;
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(5000);
    CHECK(speed(BUCKET) == 1000);
    CHECK(!control.battery_empty);
    CHECK(control.out.led == LED_YELLOW);

    radio_on = false;
    run_ms(SIGNAL_LOST_MS + 25);
    CHECK(all_stopped());
}

static void test_usb_power_is_not_a_low_battery(void)
{
    power_up();
    in.battery_mv = 800;
    run_ms(8000);
    CHECK(!control.battery_low && !control.battery_empty);
}

static void test_driver_fault(void)
{
    power_up_and_run_bucket();
    in.driver_fault = true;
    run_ms(15);
    CHECK(all_stopped());
    CHECK(control.out.led == LED_RED);

    in.driver_fault = false;
    run_ms(1100);
    CHECK(control.out.drivers_awake);
    CHECK(speed(BUCKET) == 0);                /* waits for neutral */
    centre_and_push_bucket();
    CHECK(speed(BUCKET) == 1000);
}

/* A driver on a short circuit: reports for 2 ms, tries again, reports again */
static void test_flickering_fault_is_noticed(void)
{
    power_up_and_run_bucket();
    for (int i = 0; i < 20; i++) {
        in.driver_fault = true;
        run_ms(2);
        in.driver_fault = false;
        run_ms(1);
    }
    CHECK(all_stopped());
    CHECK(control.out.led == LED_RED);
}

static void test_hardware_failure(void)
{
    power_up_and_run_bucket();
    in.hardware_failed = true;
    run_ms(1);
    CHECK(all_stopped());
    CHECK(control.out.led == LED_RED);
}

static void test_charge_and_lights(void)
{
    power_up();
    in.battery_ma = 3600;
    run_ms(100000);
    CHECK(control_used_mah(&control) == 100);

    move_stick(CHANNEL_LIGHTS, 1000);
    run_ms(50);
    CHECK(control.out.lights_on);
    move_stick(CHANNEL_LIGHTS, 0);
    run_ms(50);
    CHECK(!control.out.lights_on);
}

/* The millisecond counter starts again at 0 after 49 days */
static void test_counter_wraps_around(void)
{
    power_up();
    in.now_ms = 0xFFFFFF00u;
    run_ms(50);
    move_stick(CHANNEL_BUCKET, 1000);
    run_ms(1000);
    CHECK(speed(BUCKET) == 1000);
    radio_on = false;
    run_ms(SIGNAL_LOST_MS + 25);
    CHECK(all_stopped());
}

static void test_battery_percent(void)
{
    CHECK(battery_percent(9000) == 0);
    CHECK(battery_percent(11460) == 50);
    CHECK(battery_percent(12600) == 100);
    for (uint32_t mv = 9000; mv < 13000; mv++) {
        CHECK(battery_percent(mv) <= battery_percent(mv + 1));
    }
}

void test_control(void)
{
    test_nothing_moves_without_radio();
    test_held_stick_waits_for_neutral();
    test_each_channel_moves_its_own_motor();
    test_radio_offsets_move_nothing();
    test_reversal_takes_200_ms();
    test_signal_lost();
    test_jam();
    test_short_current_peaks_are_fine();
    test_rippling_jam_is_noticed();
    test_battery();
    test_low_battery_warning_stays();
    test_flickering_battery_is_noticed();
    test_sensor_gap_is_not_an_empty_battery();
    test_no_battery_no_motors();
    test_battery_sensor_silent();
    test_usb_power_is_not_a_low_battery();
    test_driver_fault();
    test_flickering_fault_is_noticed();
    test_hardware_failure();
    test_charge_and_lights();
    test_counter_wraps_around();
    test_battery_percent();
}
