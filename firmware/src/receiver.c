#include "receiver.h"

#include <string.h>

#include "board.h"
#include "pins.h"
#include "stm32g431xx.h"

#define BAUD  420000u   /* what ELRS uses. We get 421053, which is close enough. */

/*
 * Received bytes wait here until the main loop takes them.
 * The size must stay 256: the two positions are 8-bit numbers that wrap around by themselves.
 */
static volatile uint8_t received[256];
static volatile uint8_t write_position;   /* changed only by the interrupt */
static uint8_t read_position;             /* changed only by the main loop */

static uint8_t sending[32];
static uint8_t send_size;
static uint8_t sent;

void receiver_start(void)
{
    USART3->BRR = (CLOCK_HZ + BAUD / 2) / BAUD;
    USART3->CR1 = USART_CR1_RE              /* receive */
                | USART_CR1_TE              /* transmit */
                | USART_CR1_RXNEIE_RXFNEIE  /* interrupt for each received byte */
                | USART_CR1_UE;             /* enable */

    pin_connect(CRSF_TX, 7);
    pin_connect(CRSF_RX, 7);
    pin_add_pull_up(CRSF_RX);               /* stays quiet when no receiver is plugged in */
    NVIC_EnableIRQ(USART3_IRQn);
}

/* Runs each time a byte arrives */
void USART3_IRQHandler(void)
{
    uint32_t status = USART3->ISR;

    if (status & USART_ISR_RXNE_RXFNE) {
        received[write_position] = (uint8_t)USART3->RDR;
        write_position++;
    }

    /* Errors must be cleared, or the interrupt would repeat for ever. The damaged frame itself
       is caught later by its checksum. */
    USART3->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
}

bool receiver_read(uint8_t *byte)
{
    if (read_position == write_position) {
        return false;
    }
    *byte = received[read_position];
    read_position++;
    return true;
}

void receiver_send(const uint8_t *data, uint8_t size)
{
    bool busy = sent < send_size;

    if (busy || size > sizeof sending) {
        return;
    }
    memcpy(sending, data, size);
    send_size = size;
    sent = 0;
}

void receiver_poll(void)
{
    bool waiting = sent < send_size;

    if (waiting && (USART3->ISR & USART_ISR_TXE_TXFNF)) {
        USART3->TDR = sending[sent];
        sent++;
    }
}
