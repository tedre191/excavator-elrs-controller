/*
 * Which pin does what, named as in the schematic.
 *
 * Each name stands for two values, port and pin number, so it can be passed straight to the
 * functions below: pin_set_high(BUZZER).
 * tests/check_pins.py compares this list with the KiCad netlist.
 */
#ifndef PINS_H
#define PINS_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32g431xx.h"

/* Motor drivers: PWM sets the speed, DIR the direction, ISENSE is the current */
#define BUCKET_PWM      GPIOA, 8
#define STICK_PWM       GPIOA, 9
#define THUMB_PWM       GPIOB, 15
#define BOOM_PWM        GPIOC, 6
#define SWING_PWM       GPIOC, 7
#define RTRACK_PWM      GPIOC, 8
#define LTRACK_PWM      GPIOC, 9

#define BUCKET_DIR      GPIOB, 2
#define STICK_DIR       GPIOB, 1
#define THUMB_DIR       GPIOB, 0
#define BOOM_DIR        GPIOC, 5
#define SWING_DIR       GPIOB, 12
#define RTRACK_DIR      GPIOB, 13
#define LTRACK_DIR      GPIOB, 14

#define BUCKET_ISENSE   GPIOC, 0
#define STICK_ISENSE    GPIOC, 1
#define THUMB_ISENSE    GPIOC, 2
#define BOOM_ISENSE     GPIOC, 3
#define SWING_ISENSE    GPIOA, 0
#define RTRACK_ISENSE   GPIOA, 1
#define LTRACK_ISENSE   GPIOA, 2

/* Shared by all seven drivers, both active low */
#define MOT_nSLEEP      GPIOC, 4
#define MOT_nFAULT      GPIOA, 7

/* Outputs */
#define COUPLER_SERVO   GPIOB, 9
#define LIGHTS          GPIOB, 3
#define BUZZER          GPIOB, 5

/* Status LED, lit when the pin is low */
#define LED_RED_PIN     GPIOC, 12
#define LED_GREEN_PIN   GPIOC, 11
#define LED_BLUE_PIN    GPIOD, 2

/* ELRS receiver */
#define CRSF_TX         GPIOB, 10
#define CRSF_RX         GPIOB, 11

/* Battery sensor */
#define I2C_SCL         GPIOA, 15
#define I2C_SDA         GPIOB, 7

static inline void pin_set_high(GPIO_TypeDef *port, unsigned pin)
{
    port->BSRR = 1u << pin;
}

static inline void pin_set_low(GPIO_TypeDef *port, unsigned pin)
{
    port->BSRR = 1u << (pin + 16);
}

static inline void pin_write(GPIO_TypeDef *port, unsigned pin, bool high)
{
    if (high) {
        pin_set_high(port, pin);
    } else {
        pin_set_low(port, pin);
    }
}

static inline bool pin_is_high(GPIO_TypeDef *port, unsigned pin)
{
    return (port->IDR & (1u << pin)) != 0;
}

void pin_make_input(GPIO_TypeDef *port, unsigned pin);
void pin_make_output(GPIO_TypeDef *port, unsigned pin);
void pin_make_open_drain(GPIO_TypeDef *port, unsigned pin);
void pin_make_analog(GPIO_TypeDef *port, unsigned pin);

/* Hands the pin to a timer, serial port or other block on the chip.
   The function numbers are in the ST datasheet DS12589, table 13. */
void pin_connect(GPIO_TypeDef *port, unsigned pin, uint32_t function);

/* Keeps an unconnected input high. Call it after one of the functions above. */
void pin_add_pull_up(GPIO_TypeDef *port, unsigned pin);

#endif
