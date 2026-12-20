/* The seven DRV8876 motor drivers */
#ifndef MOTORS_H
#define MOTORS_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"

void motors_start(void);

/* Asleep, the drivers switch all motors off no matter what the speeds are */
void motors_set_awake(bool awake);

/* -1000 to 1000. Set 0 for at least a millisecond before reversing. */
void motors_set_speed(motor_id_t id, int16_t speed);

/* True while any driver reports a problem */
bool motors_have_fault(void);

#endif
