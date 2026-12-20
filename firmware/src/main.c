/*
 * Excavator motor controller.
 *
 * Once per millisecond: read the radio and sensors, let control.c decide, apply the result.
 * In between, the poll functions keep data moving. Nothing in the loop ever waits.
 */
#include "battery_sensor.h"
#include "board.h"
#include "control.h"
#include "crsf.h"
#include "motor_current.h"
#include "motors.h"
#include "receiver.h"

static crsf_t crsf;
static control_t control;
static control_inputs_t inputs;

static void start_hardware(void)
{
    board_start_watchdog();
    board_start_clocks();
    motors_start();                /* early, so the drivers are asleep as soon as possible */
    board_start_outputs();
    receiver_start();
    battery_sensor_start();
    board_start_millisecond_counter();
    inputs.hardware_failed = !motor_current_start();
}

static void read_radio(void)
{
    uint8_t byte;

    while (receiver_read(&byte)) {
        crsf_event_t event = crsf_receive_byte(&crsf, byte);

        if (event == CRSF_GOT_CHANNELS) {
            inputs.new_channels = true;
        } else if (event == CRSF_GOT_LINK_QUALITY) {
            inputs.receiver_says_link_dead = crsf.link_quality == 0;
        }
    }
}

static void read_sensors(void)
{
    inputs.driver_fault = motors_have_fault();
    inputs.battery_known = battery_sensor_read(&inputs.battery_mv, &inputs.battery_ma);
    for (int id = 0; id < MOTOR_COUNT; id++) {
        inputs.motor_ma[id] = motor_current_read_ma((motor_id_t)id);
    }
}

static void apply_outputs(const control_outputs_t *out)
{
    for (int id = 0; id < MOTOR_COUNT; id++) {
        motors_set_speed((motor_id_t)id, out->motor_speed[id]);
    }
    motors_set_awake(out->drivers_awake);
    board_set_servo(out->servo_us);
    board_set_lights(out->lights_on);
    board_set_buzzer(out->buzzer_on);
    board_set_led(out->led);
}

static void send_battery_to_radio(uint32_t now_ms)
{
    static uint32_t next_send_ms;
    bool due = (int32_t)(now_ms - next_send_ms) >= 0;

    if (!due || !inputs.battery_known) {
        return;
    }
    next_send_ms = now_ms + TELEMETRY_MS;

    uint8_t frame[CRSF_BATTERY_FRAME_SIZE];
    crsf_build_battery_frame(frame, inputs.battery_mv, inputs.battery_ma,
                             control_used_mah(&control), battery_percent(inputs.battery_mv));
    receiver_send(frame, sizeof frame);
}

static void every_millisecond(uint32_t now_ms)
{
    inputs.now_ms = now_ms;
    read_sensors();

    control_update(&control, &inputs);
    inputs.new_channels = false;

    apply_outputs(&control.out);
    send_battery_to_radio(now_ms);

    /* Only here, so the watchdog is fed only while the whole loop works */
    board_feed_watchdog();
}

int main(void)
{
    start_hardware();
    crsf_init(&crsf);
    control_init(&control);
    inputs.channels = crsf.channels;

    uint32_t last_ms = board_milliseconds();

    for (;;) {
        receiver_poll();
        motor_current_poll();
        battery_sensor_poll();
        read_radio();

        uint32_t now_ms = board_milliseconds();
        if (now_ms != last_ms) {
            last_ms = now_ms;
            every_millisecond(now_ms);
        }
    }
}
