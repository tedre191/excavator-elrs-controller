/* Serial port to the ELRS receiver. Only moves bytes; crsf.c knows what they mean. */
#ifndef RECEIVER_H
#define RECEIVER_H

#include <stdbool.h>
#include <stdint.h>

void receiver_start(void);

/* Call as often as possible. Sends the next waiting byte. */
void receiver_poll(void);

/* Returns false if nothing is waiting */
bool receiver_read(uint8_t *byte);

/* Sends in the background. Dropped if the previous data is still being sent. */
void receiver_send(const uint8_t *data, uint8_t size);

#endif
