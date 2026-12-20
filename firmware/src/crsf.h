/*
 * CRSF: the serial protocol spoken by ELRS receivers.
 *
 * Every frame looks like this:
 *
 *     0xC8 | length | type | payload ... | checksum
 *
 * "length" counts everything after itself: type, payload and checksum.
 * The checksum covers type and payload.
 *
 * No hardware access in here, so it is tested on a PC.
 */
#ifndef CRSF_H
#define CRSF_H

#include <stdbool.h>
#include <stdint.h>

#define CRSF_CHANNEL_COUNT       16
#define CRSF_MAX_FRAME_SIZE      64
#define CRSF_BATTERY_FRAME_SIZE  12

typedef enum {
    CRSF_NOTHING,          /* no complete frame yet */
    CRSF_GOT_CHANNELS,     /* channels[] was updated */
    CRSF_GOT_LINK_QUALITY, /* link_quality was updated */
    CRSF_GOT_OTHER,        /* a valid frame that we do not use */
} crsf_event_t;

typedef struct {
    int16_t channels[CRSF_CHANNEL_COUNT]; /* -1000 to 1000, 0 is centre */
    uint8_t link_quality;                 /* percent */

    /* bytes received so far */
    uint8_t buffer[CRSF_MAX_FRAME_SIZE];
    uint8_t buffered;
} crsf_t;

void crsf_init(crsf_t *crsf);

/* Give it each received byte. Returns what that byte completed. */
crsf_event_t crsf_receive_byte(crsf_t *crsf, uint8_t byte);

/* Builds the frame that shows the battery on the radio. Writes CRSF_BATTERY_FRAME_SIZE bytes. */
void crsf_build_battery_frame(uint8_t *frame, uint32_t millivolts, int32_t milliamps,
                              uint32_t used_mah, uint8_t percent_left);

/* Used by the functions above, public for the tests */
uint8_t crsf_checksum(const uint8_t *data, unsigned size);
int16_t crsf_scale_channel(uint16_t raw);

#endif
