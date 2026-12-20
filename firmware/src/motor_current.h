/* Measures what each motor draws, using the chip's analog input (ADC) */
#ifndef MOTOR_CURRENT_H
#define MOTOR_CURRENT_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"

/* Returns false if the ADC does not start. Then there is no jam protection, so do not run motors. */
bool motor_current_start(void);

/* Call as often as possible. Each call collects at most one measurement. */
void motor_current_poll(void);

/* Average since the last call for this motor */
uint16_t motor_current_read_ma(motor_id_t id);

#endif
