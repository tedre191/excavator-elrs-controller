#include "crsf.h"

#include <string.h>

#define SYNC_BYTE  0xC8

/* Positions inside a frame */
#define AT_SYNC     0
#define AT_LENGTH   1
#define AT_TYPE     2
#define AT_PAYLOAD  3

/* Frame types, and the "length" each one must have */
#define TYPE_BATTERY          0x08
#define TYPE_LINK_STATISTICS  0x14
#define TYPE_CHANNELS         0x16

#define LENGTH_BATTERY          10
#define LENGTH_LINK_STATISTICS  12
#define LENGTH_CHANNELS         24

/* Channel values on the wire */
#define RAW_CENTRE      992
#define RAW_HALF_RANGE  819   /* from centre to full stick */
#define CHANNEL_BITS    11
#define CHANNEL_MASK    0x7FF

void crsf_init(crsf_t *crsf)
{
    memset(crsf, 0, sizeof *crsf);
    crsf->link_quality = 100;   /* assume a good link until the receiver says otherwise */
}

/* CRC-8 with polynomial 0xD5 */
uint8_t crsf_checksum(const uint8_t *data, unsigned size)
{
    uint8_t crc = 0;

    for (unsigned i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            bool top_bit_set = (crc & 0x80) != 0;
            crc = (uint8_t)(crc << 1);
            if (top_bit_set) {
                crc ^= 0xD5;
            }
        }
    }
    return crc;
}

/* Turns a raw channel value into -1000 to 1000 */
int16_t crsf_scale_channel(uint16_t raw)
{
    int32_t value = ((int32_t)raw - RAW_CENTRE) * 1000 / RAW_HALF_RANGE;

    if (value > 1000) {
        value = 1000;
    }
    if (value < -1000) {
        value = -1000;
    }
    return (int16_t)value;
}

/* The 16 channels are packed back to back, 11 bits each, lowest bit first */
static void unpack_channels(crsf_t *crsf, const uint8_t *payload)
{
    uint32_t bits = 0;
    unsigned bits_available = 0;

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        while (bits_available < CHANNEL_BITS) {
            bits |= (uint32_t)*payload << bits_available;
            bits_available += 8;
            payload++;
        }
        crsf->channels[channel] = crsf_scale_channel(bits & CHANNEL_MASK);
        bits >>= CHANNEL_BITS;
        bits_available -= CHANNEL_BITS;
    }
}

static crsf_event_t use_frame(crsf_t *crsf)
{
    uint8_t type = crsf->buffer[AT_TYPE];
    uint8_t length = crsf->buffer[AT_LENGTH];
    const uint8_t *payload = &crsf->buffer[AT_PAYLOAD];

    if (type == TYPE_CHANNELS && length == LENGTH_CHANNELS) {
        unpack_channels(crsf, payload);
        return CRSF_GOT_CHANNELS;
    }
    if (type == TYPE_LINK_STATISTICS && length == LENGTH_LINK_STATISTICS) {
        crsf->link_quality = payload[2];
        return CRSF_GOT_LINK_QUALITY;
    }
    return CRSF_GOT_OTHER;
}

static void remove_bytes(crsf_t *crsf, uint8_t count)
{
    crsf->buffered = (uint8_t)(crsf->buffered - count);
    memmove(crsf->buffer, crsf->buffer + count, crsf->buffered);
}

crsf_event_t crsf_receive_byte(crsf_t *crsf, uint8_t byte)
{
    crsf->buffer[crsf->buffered] = byte;
    crsf->buffered++;

    /*
     * Look for a frame at the start of the buffer. If the bytes there cannot be one, remove a
     * single byte and look again: the real start may be hiding among the rest.
     * The buffer never overflows, because a valid length always fits in it.
     */
    while (crsf->buffered > AT_LENGTH) {
        uint8_t length = crsf->buffer[AT_LENGTH];
        bool starts_like_a_frame = crsf->buffer[AT_SYNC] == SYNC_BYTE
                                && length >= 2
                                && length <= CRSF_MAX_FRAME_SIZE - 2;
        if (!starts_like_a_frame) {
            remove_bytes(crsf, 1);
            continue;
        }

        uint8_t frame_size = (uint8_t)(length + 2);
        if (crsf->buffered < frame_size) {
            return CRSF_NOTHING;   /* the rest is still on its way */
        }

        uint8_t received_checksum = crsf->buffer[frame_size - 1];
        if (crsf_checksum(&crsf->buffer[AT_TYPE], length - 1u) != received_checksum) {
            remove_bytes(crsf, 1);
            continue;
        }

        crsf_event_t event = use_frame(crsf);
        remove_bytes(crsf, frame_size);
        return event;
    }
    return CRSF_NOTHING;
}

static uint16_t to_tenths(uint32_t thousandths)
{
    uint32_t tenths = (thousandths + 50) / 100;
    return tenths > UINT16_MAX ? UINT16_MAX : (uint16_t)tenths;
}

void crsf_build_battery_frame(uint8_t *frame, uint32_t millivolts, int32_t milliamps,
                              uint32_t used_mah, uint8_t percent_left)
{
    uint16_t volts_x10 = to_tenths(millivolts);
    uint16_t amps_x10 = milliamps > 0 ? to_tenths((uint32_t)milliamps) : 0;

    if (used_mah > 0xFFFFFF) {
        used_mah = 0xFFFFFF;       /* the field is 24 bits wide */
    }

    frame[AT_SYNC] = SYNC_BYTE;
    frame[AT_LENGTH] = LENGTH_BATTERY;
    frame[AT_TYPE] = TYPE_BATTERY;
    frame[3] = (uint8_t)(volts_x10 >> 8);
    frame[4] = (uint8_t)volts_x10;
    frame[5] = (uint8_t)(amps_x10 >> 8);
    frame[6] = (uint8_t)amps_x10;
    frame[7] = (uint8_t)(used_mah >> 16);
    frame[8] = (uint8_t)(used_mah >> 8);
    frame[9] = (uint8_t)used_mah;
    frame[10] = percent_left;
    frame[11] = crsf_checksum(&frame[AT_TYPE], LENGTH_BATTERY - 1);
}
