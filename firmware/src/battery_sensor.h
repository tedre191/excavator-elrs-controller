/*
 * Battery voltage and current from the INA219 chip, over I2C.
 *
 * It never waits for the INA219. A dead or stuck sensor only costs the battery reading; it cannot
 * hold up the motors or the signal-loss stop.
 */
#ifndef BATTERY_SENSOR_H
#define BATTERY_SENSOR_H

#include <stdbool.h>
#include <stdint.h>

void battery_sensor_start(void);

/* Call as often as possible. Does one small step each time. */
void battery_sensor_poll(void);

/* Returns false if the sensor has not answered for half a second */
bool battery_sensor_read(uint32_t *millivolts, int32_t *milliamps);

#endif
