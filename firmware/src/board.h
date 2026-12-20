/*
 * Chip start-up, time, watchdog and the simple outputs.
 *
 * The chip stays on its internal 16 MHz oscillator, as after a reset. That is fast enough here and
 * leaves no clock setup that could fail.
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "control.h"

#define CLOCK_HZ  16000000u

/* Call these two first, in this order */
void board_start_watchdog(void);
void board_start_clocks(void);

void board_start_outputs(void);
void board_start_millisecond_counter(void);

/* Restarts the chip if this is not called for about 100 ms */
void board_feed_watchdog(void);

uint32_t board_milliseconds(void);

/* Waits at least this long. Only for short waits while starting a part of the chip. */
void board_wait_us(uint32_t microseconds);

void board_set_led(led_color_t color);
void board_set_buzzer(bool on);
void board_set_lights(bool on);
void board_set_servo(uint16_t pulse_us);   /* 0 means no pulses */

#endif
