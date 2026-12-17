#ifndef BIOIES_STREAM_PROTOCOL_H
#define BIOIES_STREAM_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    BIOIES_VERSION = 3,
    BIOIES_SAMPLE_BLOCK = 1,
    BIOIES_HEADER_BYTES = 32,
    BIOIES_MAX_PACKET_BYTES = 244,
    BIOIES_MAX_SAMPLES = 53,
    BIOIES_FLAG_GAP_BEFORE = 1,
    BIOIES_FLAG_PARTIAL = 2,
    BIOIES_FLAG_TIMING_INVALID = 4,
    BIOIES_FORMAT_ECG24 = 1,
    BIOIES_FORMAT_PPG16 = 2
};

typedef enum {
    BIOIES_OK = 0,
    BIOIES_INVALID_ARGUMENT,
    BIOIES_INVALID_LENGTH,
    BIOIES_UNSUPPORTED_VERSION,
    BIOIES_UNSUPPORTED_TYPE,
    BIOIES_INVALID_HEADER,
    BIOIES_INVALID_FORMAT,
    BIOIES_INVALID_COUNT,
    BIOIES_INVALID_DELTA,
    BIOIES_INVALID_VALUE,
    BIOIES_TICK_OVERFLOW,
    BIOIES_BUFFER_TOO_SMALL
} bioies_status_t;

typedef struct {
    uint16_t delta_us;
    int32_t raw_value;
} bioies_sample_t;

/* In-memory model; never transmit its struct representation. */
typedef struct {
    uint16_t flags;
    uint32_t stream_id;
    uint32_t packet_sequence;
    uint32_t first_sample_index;
    uint64_t first_tick_us;
    uint16_t sample_count;
    uint8_t channel_id;
    uint8_t sample_format;
    bioies_sample_t samples[BIOIES_MAX_SAMPLES];
} bioies_sample_block_t;

/* Buffers must not overlap. On failure, dst is unchanged and written is zero. */
bioies_status_t bioies_encode_block(const bioies_sample_block_t *block,
                                    uint8_t *dst, size_t capacity, size_t *written);

/* Buffers must not overlap. On failure, out is unchanged. */
bioies_status_t bioies_decode_block(const uint8_t *src, size_t length,
                                    bioies_sample_block_t *out);

#ifdef __cplusplus
}
#endif
#endif
