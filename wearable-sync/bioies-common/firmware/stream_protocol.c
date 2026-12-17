#include "stream_protocol.h"

#include <limits.h>
#include <string.h>

static uint64_t read_le(const uint8_t *src, size_t width)
{
    uint64_t value = 0;
    for (size_t i = 0; i < width; ++i) {
        value |= (uint64_t)src[i] << (8 * i);
    }
    return value;
}

static void write_le(uint8_t *dst, uint64_t value, size_t width)
{
    for (size_t i = 0; i < width; ++i) {
        dst[i] = (uint8_t)(value >> (8 * i));
    }
}

static size_t value_width(uint8_t format)
{
    return format == BIOIES_FORMAT_ECG24 ? 3 : 2;
}

static bioies_status_t validate(const bioies_sample_block_t *block)
{
    const uint16_t known_flags = BIOIES_FLAG_GAP_BEFORE | BIOIES_FLAG_PARTIAL |
                                 BIOIES_FLAG_TIMING_INVALID;
    if ((block->flags & ~known_flags) != 0 || block->stream_id == 0 ||
        block->channel_id == 0 || block->channel_id > 8) {
        return BIOIES_INVALID_HEADER;
    }
    if (block->sample_format != BIOIES_FORMAT_ECG24 &&
        block->sample_format != BIOIES_FORMAT_PPG16) {
        return BIOIES_INVALID_FORMAT;
    }
    const size_t stride = 2 + value_width(block->sample_format);
    const size_t max_samples = (BIOIES_MAX_PACKET_BYTES - BIOIES_HEADER_BYTES) / stride;
    if (block->sample_count == 0 || block->sample_count > max_samples) {
        return BIOIES_INVALID_COUNT;
    }
    if (block->first_tick_us > INT64_MAX) {
        return BIOIES_TICK_OVERFLOW;
    }
    for (size_t i = 0; i < block->sample_count; ++i) {
        const bioies_sample_t *sample = &block->samples[i];
        if ((i == 0 && sample->delta_us != 0) ||
            (i > 0 && sample->delta_us <= block->samples[i - 1].delta_us)) {
            return BIOIES_INVALID_DELTA;
        }
        const int32_t low = block->sample_format == BIOIES_FORMAT_ECG24 ? -8388608 : -32768;
        const int32_t high = block->sample_format == BIOIES_FORMAT_ECG24 ? 8388607 : 32767;
        if (sample->raw_value < low || sample->raw_value > high) {
            return BIOIES_INVALID_VALUE;
        }
        if (block->first_tick_us > (uint64_t)INT64_MAX - sample->delta_us) {
            return BIOIES_TICK_OVERFLOW;
        }
    }
    return BIOIES_OK;
}

bioies_status_t bioies_encode_block(const bioies_sample_block_t *block,
                                    uint8_t *dst, size_t capacity, size_t *written)
{
    if (written == NULL) return BIOIES_INVALID_ARGUMENT;
    *written = 0;
    if (block == NULL || dst == NULL) return BIOIES_INVALID_ARGUMENT;
    const bioies_status_t status = validate(block);
    if (status != BIOIES_OK) return status;
    const size_t width = value_width(block->sample_format);
    const size_t length = BIOIES_HEADER_BYTES + block->sample_count * (2 + width);
    if (capacity < length) return BIOIES_BUFFER_TOO_SMALL;

    memset(dst, 0, BIOIES_HEADER_BYTES);
    dst[0] = BIOIES_VERSION;
    dst[1] = BIOIES_SAMPLE_BLOCK;
    write_le(dst + 2, block->flags, 2);
    write_le(dst + 4, block->stream_id, 4);
    write_le(dst + 8, block->packet_sequence, 4);
    write_le(dst + 12, block->first_sample_index, 4);
    write_le(dst + 16, block->first_tick_us, 8);
    write_le(dst + 24, block->sample_count, 2);
    dst[26] = block->channel_id;
    dst[27] = block->sample_format;
    write_le(dst + 28, BIOIES_HEADER_BYTES, 2);
    for (size_t i = 0; i < block->sample_count; ++i) {
        uint8_t *sample = dst + BIOIES_HEADER_BYTES + i * (2 + width);
        write_le(sample, block->samples[i].delta_us, 2);
        write_le(sample + 2, (uint32_t)block->samples[i].raw_value, width);
    }
    *written = length;
    return BIOIES_OK;
}

bioies_status_t bioies_decode_block(const uint8_t *src, size_t length,
                                    bioies_sample_block_t *out)
{
    if (src == NULL || out == NULL) return BIOIES_INVALID_ARGUMENT;
    if (length < BIOIES_HEADER_BYTES || length > BIOIES_MAX_PACKET_BYTES) {
        return BIOIES_INVALID_LENGTH;
    }
    if (src[0] != BIOIES_VERSION) return BIOIES_UNSUPPORTED_VERSION;
    if (src[1] != BIOIES_SAMPLE_BLOCK) return BIOIES_UNSUPPORTED_TYPE;
    if (read_le(src + 28, 2) != BIOIES_HEADER_BYTES || read_le(src + 30, 2) != 0) {
        return BIOIES_INVALID_HEADER;
    }
    bioies_sample_block_t block = {0};
    block.flags = (uint16_t)read_le(src + 2, 2);
    block.stream_id = (uint32_t)read_le(src + 4, 4);
    block.packet_sequence = (uint32_t)read_le(src + 8, 4);
    block.first_sample_index = (uint32_t)read_le(src + 12, 4);
    block.first_tick_us = read_le(src + 16, 8);
    block.sample_count = (uint16_t)read_le(src + 24, 2);
    block.channel_id = src[26];
    block.sample_format = src[27];
    if (block.sample_format != BIOIES_FORMAT_ECG24 && block.sample_format != BIOIES_FORMAT_PPG16) {
        return BIOIES_INVALID_FORMAT;
    }
    const size_t width = value_width(block.sample_format);
    const size_t max_samples = (BIOIES_MAX_PACKET_BYTES - BIOIES_HEADER_BYTES) / (2 + width);
    if (block.sample_count == 0 || block.sample_count > max_samples) return BIOIES_INVALID_COUNT;
    if (length != BIOIES_HEADER_BYTES + block.sample_count * (2 + width)) {
        return BIOIES_INVALID_LENGTH;
    }
    for (size_t i = 0; i < block.sample_count; ++i) {
        const uint8_t *sample = src + BIOIES_HEADER_BYTES + i * (2 + width);
        block.samples[i].delta_us = (uint16_t)read_le(sample, 2);
        const uint32_t raw = (uint32_t)read_le(sample + 2, width);
        const int64_t modulus = (int64_t)1 << (8 * width);
        block.samples[i].raw_value = (int32_t)(raw >= (uint32_t)(modulus / 2) ?
                                               (int64_t)raw - modulus : raw);
    }
    const bioies_status_t status = validate(&block);
    if (status != BIOIES_OK) return status;
    *out = block;
    return BIOIES_OK;
}
