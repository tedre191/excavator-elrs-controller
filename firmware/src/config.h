/*
 * Every number you may want to tune.
 * Values marked MEASURE are guesses until tried on the machine.
 */
#ifndef CONFIG_H
#define CONFIG_H

typedef enum {
    BUCKET,
    STICK,
    THUMB,
    BOOM,          /* two actuators on one driver */
    SWING,
    RIGHT_TRACK,
    LEFT_TRACK,
    MOTOR_COUNT
} motor_id_t;

/* ---- Radio channels, as numbered in the EdgeTX "Excavator" model ---- */

#define CHANNEL_BUCKET       1
#define CHANNEL_STICK        2
#define CHANNEL_THUMB        3
#define CHANNEL_BOOM         4
#define CHANNEL_COUPLER      5
#define CHANNEL_SWING        6
#define CHANNEL_RIGHT_TRACK  7
#define CHANNEL_LEFT_TRACK   8
#define CHANNEL_LIGHTS       9     /* not in the EdgeTX model yet; missing means off */

/* ---- Motors ---- */

/* Stick movement that is ignored around the centre. 1000 is full stick.
   The EdgeTX model adds output offsets of up to 40, so stay well above that. */
#define DEADBAND  80

/* Time from standstill to full speed. A full reversal takes twice as long. */
#define RAMP_MS  100

/* A motor that draws more than its limit for JAM_TIME_MS is stopped. MEASURE.
   Keep the limits below 2750 mA: the drivers stop there and higher currents cannot be measured. */
#define JAM_TIME_MS              500
#define JAM_LIMIT_MA_BUCKET      1500
#define JAM_LIMIT_MA_STICK       1500
#define JAM_LIMIT_MA_THUMB       1500
#define JAM_LIMIT_MA_BOOM        2500
#define JAM_LIMIT_MA_SWING       800
#define JAM_LIMIT_MA_RIGHT_TRACK 800
#define JAM_LIMIT_MA_LEFT_TRACK  800

/* Set to true if a motor turns the wrong way */
#define REVERSE_BUCKET       false
#define REVERSE_STICK        false
#define REVERSE_THUMB        false
#define REVERSE_BOOM         false
#define REVERSE_SWING        false
#define REVERSE_RIGHT_TRACK  false
#define REVERSE_LEFT_TRACK   false

/* ---- Coupler servo ---- */

#define SERVO_MIN_US  1000
#define SERVO_MAX_US  2000

/* ---- Radio link ---- */

#define SIGNAL_LOST_MS  300        /* no stick data for this long: stop everything */
#define TELEMETRY_MS    200        /* how often the battery is reported to the radio */

/* ---- Battery: 3S LiPo, voltages under load ---- */

#define BATTERY_PRESENT_MV    6000   /* below this there is no battery, only USB power: no motors */
#define BATTERY_ABSENT_TIME_MS  100
#define BATTERY_REMOVED_TIME_MS 2000 /* gone this long: forget the warnings, the next one may be full */
#define BATTERY_LOW_MV        10500  /* warn until the next power-up */
#define BATTERY_LOW_TIME_MS   2000
#define BATTERY_EMPTY_MV      9900   /* stop the motors until the next power-up */
#define BATTERY_EMPTY_TIME_MS 3000

/* ---- Motor driver faults ---- */

#define FAULT_IGNORE_MS   5        /* the fault line is not reliable right after waking the drivers */
#define FAULT_CONFIRM_MS  10
#define FAULT_PAUSE_MS    1000     /* wait this long before trying again */

#endif
