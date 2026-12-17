#ifndef BIOIES_SAMPLE_BLOCKS_H
#define BIOIES_SAMPLE_BLOCKS_H

#include "stream_protocol.h"
#include <stdbool.h>

typedef enum { SB_FREE, SB_FILLING, SB_READY, SB_COPYING } sb_state_t;
typedef enum { SB_OK, SB_EMPTY, SB_BUSY, SB_FULL, SB_STOPPED, SB_INVALID, SB_STALE } sb_result_t;

typedef struct {
    uint32_t stream_id;
    uint16_t samples_per_block;
    uint8_t channel_id;
    uint8_t sample_format;
} sb_config_t;

typedef struct {
    bioies_sample_block_t block;
    sb_state_t state;
    uint64_t generation;
} sb_slot_t;

typedef struct {
    sb_config_t config;
    sb_slot_t slots[2];
    uint8_t ready[2], ready_head, ready_count;
    int8_t filling;
    bool running, faulted, have_sample;
    uint32_t next_sequence, last_index;
    uint64_t last_tick, next_generation;
    uint64_t samples_accepted, samples_rejected, blocks_sealed, partial_blocks;
    uint64_t full_faults, invalid_faults;
} sample_blocks_t;

typedef struct {
    const sample_blocks_t *owner;
    const bioies_sample_block_t *block;
    uint64_t generation;
    uint8_t slot;
} sb_lease_t;

/* Fresh/quiescent storage only. All other calls require caller serialization. */
sb_result_t sample_blocks_init(sample_blocks_t *pool, const sb_config_t *config);
sb_result_t sample_blocks_append(sample_blocks_t *pool, uint32_t index, uint64_t tick_us, int32_t value);
sb_result_t sample_blocks_stop(sample_blocks_t *pool);
/* One consumer lease at a time; its block stays immutable until return. */
sb_result_t sample_blocks_take(sample_blocks_t *pool, sb_lease_t *lease);
sb_result_t sample_blocks_release(sample_blocks_t *pool, const sb_lease_t *lease);
/* Put an unconsumed block back at the FIFO front. */
sb_result_t sample_blocks_retry(sample_blocks_t *pool, const sb_lease_t *lease);

#endif
