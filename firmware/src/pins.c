#include "pins.h"

enum {
    MODE_INPUT = 0,
    MODE_OUTPUT = 1,
    MODE_CONNECTED = 2,
    MODE_ANALOG = 3,
};

static void set_mode(GPIO_TypeDef *port, unsigned pin, uint32_t mode)
{
    unsigned shift = pin * 2;      /* two bits per pin */

    port->PUPDR &= ~(3u << shift); /* no pull-up or pull-down, unless asked for below */
    port->MODER = (port->MODER & ~(3u << shift)) | (mode << shift);
}

void pin_add_pull_up(GPIO_TypeDef *port, unsigned pin)
{
    port->PUPDR |= 1u << (pin * 2);
}

void pin_make_input(GPIO_TypeDef *port, unsigned pin)
{
    set_mode(port, pin, MODE_INPUT);
}

void pin_make_output(GPIO_TypeDef *port, unsigned pin)
{
    set_mode(port, pin, MODE_OUTPUT);
}

void pin_make_analog(GPIO_TypeDef *port, unsigned pin)
{
    set_mode(port, pin, MODE_ANALOG);
}

void pin_make_open_drain(GPIO_TypeDef *port, unsigned pin)
{
    port->OTYPER |= 1u << pin;
}

void pin_connect(GPIO_TypeDef *port, unsigned pin, uint32_t function)
{
    volatile uint32_t *selector = &port->AFR[pin / 8];   /* four bits per pin, eight pins each */
    unsigned shift = (pin % 8) * 4;

    *selector = (*selector & ~(0xFu << shift)) | (function << shift);
    set_mode(port, pin, MODE_CONNECTED);
}
