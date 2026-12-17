#include "stream_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t assertions;
#define CHECK(condition) do { ++assertions; assert(condition); } while (0)

static size_t from_hex(const char *hex, uint8_t *bytes)
{
    const size_t length = strlen(hex);
    CHECK(length % 2 == 0 && length / 2 <= BIOIES_MAX_PACKET_BYTES);
    for (size_t i = 0; i < length / 2; ++i) {
        unsigned value;
        CHECK(sscanf(hex + 2 * i, "%2x", &value) == 1);
        bytes[i] = (uint8_t)value;
    }
    return length / 2;
}

static void same_block(const bioies_sample_block_t *a, const bioies_sample_block_t *b)
{
    CHECK(a->flags == b->flags && a->stream_id == b->stream_id);
    CHECK(a->packet_sequence == b->packet_sequence && a->first_sample_index == b->first_sample_index);
    CHECK(a->first_tick_us == b->first_tick_us && a->sample_count == b->sample_count);
    CHECK(a->channel_id == b->channel_id && a->sample_format == b->sample_format);
    for (size_t i = 0; i < a->sample_count; ++i) {
        CHECK(a->samples[i].delta_us == b->samples[i].delta_us);
        CHECK(a->samples[i].raw_value == b->samples[i].raw_value);
    }
}

static void reject_unchanged(const uint8_t *bytes, size_t length)
{
    bioies_sample_block_t out;
    memset(&out, 0xa5, sizeof out);
    unsigned char before[sizeof out];
    memcpy(before, &out, sizeof out);
    CHECK(bioies_decode_block(bytes, length, &out) != BIOIES_OK);
    CHECK(memcmp(before, &out, sizeof out) == 0);
}

static size_t golden_vectors(const char *path)
{
    FILE *file = fopen(path, "r");
    CHECK(file != NULL);
    char line[4096];
    size_t cases = 0;
    while (fgets(line, sizeof line, file)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        line[strcspn(line, "\r\n")] = '\0';
        char *field[10];
        field[0] = line;
        for (size_t i = 1; i < 10; ++i) {
            char *tab = strchr(field[i - 1], '\t');
            CHECK(tab != NULL);
            *tab = '\0';
            field[i] = tab + 1;
        }
        bioies_sample_block_t expected = {0};
        expected.sample_format = (uint8_t)strtoul(field[1], NULL, 10);
        expected.flags = (uint16_t)strtoul(field[2], NULL, 10);
        expected.stream_id = (uint32_t)strtoul(field[3], NULL, 10);
        expected.packet_sequence = (uint32_t)strtoul(field[4], NULL, 10);
        expected.first_sample_index = (uint32_t)strtoul(field[5], NULL, 10);
        expected.first_tick_us = strtoull(field[6], NULL, 10);
        expected.channel_id = (uint8_t)strtoul(field[7], NULL, 10);
        char *cursor = field[8];
        do {
            CHECK(expected.sample_count < BIOIES_MAX_SAMPLES);
            char *colon = strchr(cursor, ':');
            CHECK(colon != NULL);
            *colon = '\0';
            bioies_sample_t *sample = &expected.samples[expected.sample_count++];
            sample->delta_us = (uint16_t)strtoul(cursor, NULL, 10);
            sample->raw_value = (int32_t)strtol(colon + 1, NULL, 10);
            cursor = strchr(colon + 1, ',');
            if (cursor != NULL) ++cursor;
        } while (cursor != NULL);

        uint8_t golden[BIOIES_MAX_PACKET_BYTES], encoded[BIOIES_MAX_PACKET_BYTES];
        const size_t length = from_hex(field[9], golden);
        size_t written = 0;
        CHECK(bioies_encode_block(&expected, encoded, sizeof encoded, &written) == BIOIES_OK);
        CHECK(length == written && memcmp(golden, encoded, length) == 0);
        bioies_sample_block_t actual;
        CHECK(bioies_decode_block(golden, length, &actual) == BIOIES_OK);
        same_block(&expected, &actual);
        for (size_t cut = 0; cut < length; ++cut) reject_unchanged(golden, cut);
        printf("PASS golden: %s (%zu bytes)\n", field[0], length);
        ++cases;
    }
    CHECK(fclose(file) == 0 && cases == 4);
    return cases;
}

static bioies_sample_block_t valid_block(void)
{
    bioies_sample_block_t block = {0};
    block.stream_id = 1;
    block.channel_id = 1;
    block.sample_format = BIOIES_FORMAT_ECG24;
    block.sample_count = 2;
    block.samples[1].delta_us = 4000;
    return block;
}

static void invalid_inputs(void)
{
    bioies_sample_block_t block = valid_block();
    uint8_t bytes[BIOIES_MAX_PACKET_BYTES + 1];
    size_t length = 999;
    CHECK(bioies_encode_block(NULL, bytes, sizeof bytes, &length) == BIOIES_INVALID_ARGUMENT);
    CHECK(length == 0);
    CHECK(bioies_encode_block(&block, bytes, sizeof bytes, NULL) == BIOIES_INVALID_ARGUMENT);
    CHECK(bioies_decode_block(NULL, 0, &block) == BIOIES_INVALID_ARGUMENT);
    CHECK(bioies_decode_block(bytes, 0, NULL) == BIOIES_INVALID_ARGUMENT);

    for (unsigned mode = 0; mode < 11; ++mode) {
        block = valid_block();
        switch (mode) {
        case 0: block.stream_id = 0; break;
        case 1: block.channel_id = 0; break;
        case 2: block.flags = 8; break;
        case 3: block.sample_format = 3; break;
        case 4: block.sample_count = 0; break;
        case 5: block.sample_count = 43; break;
        case 6: block.samples[0].delta_us = 1; break;
        case 7: block.samples[1].delta_us = 0; break;
        case 8: block.samples[0].raw_value = 8388608; break;
        case 9: block.first_tick_us = UINT64_MAX; break;
        case 10: block.first_tick_us = INT64_MAX - 3999; break;
        }
        memset(bytes, 0xa5, sizeof bytes);
        length = 999;
        CHECK(bioies_encode_block(&block, bytes, sizeof bytes, &length) != BIOIES_OK);
        CHECK(length == 0);
        for (size_t i = 0; i < sizeof bytes; ++i) CHECK(bytes[i] == 0xa5);
    }
    block = valid_block();
    memset(bytes, 0xa5, sizeof bytes);
    CHECK(bioies_encode_block(&block, bytes, 41, &length) == BIOIES_BUFFER_TOO_SMALL);
    CHECK(length == 0 && bytes[0] == 0xa5);
    CHECK(bioies_encode_block(&block, bytes, sizeof bytes, &length) == BIOIES_OK);
    const size_t offsets[] = {0, 1, 2, 4, 24, 26, 27, 28, 30, 32};
    const uint8_t values[] = {2, 2, 8, 0, 0, 9, 3, 31, 1, 1};
    for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        const uint8_t saved = bytes[offsets[i]];
        bytes[offsets[i]] = values[i];
        reject_unchanged(bytes, length);
        bytes[offsets[i]] = saved;
    }
    reject_unchanged(bytes, length + 1);
    reject_unchanged(bytes, sizeof bytes);
}

static uint32_t random_state = 0x12345678;
static uint32_t next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static void roundtrips_and_mutations(void)
{
    for (unsigned trial = 0; trial < 10000; ++trial) {
        bioies_sample_block_t block = valid_block();
        block.sample_format = trial % 2 ? BIOIES_FORMAT_ECG24 : BIOIES_FORMAT_PPG16;
        const unsigned maximum = block.sample_format == BIOIES_FORMAT_ECG24 ? 42 : 53;
        block.sample_count = (uint16_t)(1 + next_random() % maximum);
        block.flags = (uint16_t)(next_random() % 8);
        block.packet_sequence = next_random();
        block.first_sample_index = next_random();
        block.first_tick_us = ((uint64_t)next_random() << 24) | next_random();
        for (size_t i = 0; i < block.sample_count; ++i) {
            block.samples[i].delta_us = (uint16_t)(i * 1000);
            const int32_t range = block.sample_format == BIOIES_FORMAT_ECG24 ? 16777216 : 65536;
            block.samples[i].raw_value = (int32_t)(next_random() % (uint32_t)range) - range / 2;
        }
        uint8_t bytes[BIOIES_MAX_PACKET_BYTES], reencoded[BIOIES_MAX_PACKET_BYTES];
        size_t length, second_length;
        bioies_sample_block_t decoded;
        CHECK(bioies_encode_block(&block, bytes, sizeof bytes, &length) == BIOIES_OK);
        CHECK(bioies_decode_block(bytes, length, &decoded) == BIOIES_OK);
        same_block(&block, &decoded);
        bytes[next_random() % length] ^= (uint8_t)(1u << (next_random() % 8));
        if (bioies_decode_block(bytes, length, &decoded) == BIOIES_OK) {
            CHECK(bioies_encode_block(&decoded, reencoded, sizeof reencoded, &second_length) == BIOIES_OK);
            CHECK(length == second_length && memcmp(bytes, reencoded, length) == 0);
        }
        const size_t random_length = next_random() % (BIOIES_MAX_PACKET_BYTES + 1);
        for (size_t i = 0; i < random_length; ++i) bytes[i] = (uint8_t)next_random();
        (void)bioies_decode_block(bytes, random_length, &decoded);
    }
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const size_t vectors = golden_vectors(argv[1]);
    invalid_inputs();
    roundtrips_and_mutations();
    printf("PASS: %zu golden vectors, 10000 randomized trials, %zu assertions\n", vectors, assertions);
    return 0;
}
