#include <string.h>

#include "../src/crsf.h"
#include "check.h"

#define CHANNELS_FRAME_SIZE  26
#define LINK_FRAME_SIZE      14

static crsf_t crsf;

/* Packs the channels one bit at a time: slow, but clearly different from the code under test */
static void build_channels_frame(uint8_t *frame, const uint16_t *raw)
{
    memset(frame, 0, CHANNELS_FRAME_SIZE);
    frame[0] = 0xC8;
    frame[1] = 24;
    frame[2] = 0x16;
    for (int channel = 0; channel < 16; channel++) {
        for (int bit = 0; bit < 11; bit++) {
            int position = channel * 11 + bit;
            if (raw[channel] >> bit & 1) {
                frame[3 + position / 8] |= (uint8_t)(1 << (position % 8));
            }
        }
    }
    frame[25] = crsf_checksum(frame + 2, 23);
}

static void build_example_frame(uint8_t *frame)
{
    uint16_t raw[16];

    for (int i = 0; i < 16; i++) {
        raw[i] = 992;
    }
    raw[0] = 172;
    raw[1] = 1811;
    raw[15] = 1811;
    build_channels_frame(frame, raw);
}

/* Returns how often the wanted event happened */
static int receive(const uint8_t *data, unsigned size, crsf_event_t wanted)
{
    int count = 0;

    for (unsigned i = 0; i < size; i++) {
        if (crsf_receive_byte(&crsf, data[i]) == wanted) {
            count++;
        }
    }
    return count;
}

static void test_checksum(void)
{
    /* published check value for this CRC */
    CHECK(crsf_checksum((const uint8_t *)"123456789", 9) == 0xBC);
}

static void test_channels(void)
{
    uint8_t frame[CHANNELS_FRAME_SIZE];

    build_example_frame(frame);
    crsf_init(&crsf);
    CHECK(receive(frame, sizeof frame, CRSF_GOT_CHANNELS) == 1);
    CHECK(crsf.channels[0] == -1000);
    CHECK(crsf.channels[1] == 1000);
    CHECK(crsf.channels[2] == 0);
    CHECK(crsf.channels[14] == 0);
    CHECK(crsf.channels[15] == 1000);

    CHECK(crsf_scale_channel(0) == -1000);
    CHECK(crsf_scale_channel(2047) == 1000);
}

static void test_recovers_after_garbage(void)
{
    /* includes bytes that look like the start of a frame */
    const uint8_t garbage[] = { 0x00, 0xC8, 0xFF, 0xC8, 0x18, 0x16, 0xC8, 0x01 };
    uint8_t frame[CHANNELS_FRAME_SIZE];
    int received = 0;

    build_example_frame(frame);
    crsf_init(&crsf);
    receive(garbage, sizeof garbage, CRSF_GOT_CHANNELS);
    for (int i = 0; i < 4; i++) {
        received += receive(frame, sizeof frame, CRSF_GOT_CHANNELS);
    }
    CHECK(received >= 3);
}

static void test_rejects_any_single_wrong_bit(void)
{
    uint8_t frame[CHANNELS_FRAME_SIZE];

    build_example_frame(frame);
    for (unsigned bit = 0; bit < CHANNELS_FRAME_SIZE * 8; bit++) {
        uint8_t damaged[CHANNELS_FRAME_SIZE];

        memcpy(damaged, frame, sizeof frame);
        damaged[bit / 8] ^= (uint8_t)(1 << (bit % 8));
        crsf_init(&crsf);
        CHECK(receive(damaged, sizeof damaged, CRSF_GOT_CHANNELS) == 0);
    }
}

/* The buffer must survive anything, and a good frame must get through afterwards */
static void test_random_bytes(void)
{
    uint32_t random = 12345;
    uint8_t frame[CHANNELS_FRAME_SIZE];

    crsf_init(&crsf);
    for (int i = 0; i < 1000000; i++) {
        random = random * 1664525u + 1013904223u;
        uint8_t byte = (uint8_t)(random >> 24);
        if (byte < 60) {
            byte = 0xC8;    /* many false starts */
        }
        crsf_receive_byte(&crsf, byte);
        CHECK(crsf.buffered < CRSF_MAX_FRAME_SIZE);
    }
    build_example_frame(frame);
    int received = 0;
    for (int i = 0; i < 5; i++) {
        received += receive(frame, sizeof frame, CRSF_GOT_CHANNELS);
    }
    CHECK(received >= 1);
}

static void test_link_quality(void)
{
    uint8_t frame[LINK_FRAME_SIZE] = { 0xC8, 12, 0x14, 0, 0, 0 };

    frame[13] = crsf_checksum(frame + 2, 11);
    crsf_init(&crsf);
    CHECK(crsf.link_quality == 100);
    CHECK(receive(frame, sizeof frame, CRSF_GOT_LINK_QUALITY) == 1);
    CHECK(crsf.link_quality == 0);
}

static void test_battery_frame(void)
{
    /* 11.8 V, 2.3 A, 70000 mAh, 55 % */
    const uint8_t expected[11] = { 0xC8, 10, 0x08, 0, 118, 0, 23, 0x01, 0x11, 0x70, 55 };
    uint8_t frame[CRSF_BATTERY_FRAME_SIZE];

    crsf_build_battery_frame(frame, 11840, 2340, 70000, 55);
    CHECK(memcmp(frame, expected, sizeof expected) == 0);
    CHECK(frame[11] == crsf_checksum(frame + 2, 9));

    /* a small negative reading is shown as 0 A */
    crsf_build_battery_frame(frame, 0, -500, 0, 0);
    CHECK(frame[5] == 0 && frame[6] == 0);
}

void test_crsf(void)
{
    test_checksum();
    test_channels();
    test_recovers_after_garbage();
    test_rejects_any_single_wrong_bit();
    test_random_bytes();
    test_link_quality();
    test_battery_frame();
}
