#include "sample_blocks.h"
#include <limits.h>
#include <string.h>

static void seal(sample_blocks_t *pool)
{
    if (pool->filling < 0) return;
    const uint8_t index = (uint8_t)pool->filling;
    sb_slot_t *slot = &pool->slots[index];
    if (slot->block.sample_count < pool->config.samples_per_block) {
        slot->block.flags |= BIOIES_FLAG_PARTIAL;
        ++pool->partial_blocks;
    }
    slot->state = SB_READY;
    pool->ready[(pool->ready_head + pool->ready_count) % 2] = index;
    ++pool->ready_count;
    ++pool->blocks_sealed;
    pool->filling = -1;
}

static sb_result_t fail(sample_blocks_t *pool, sb_result_t reason)
{
    ++pool->samples_rejected;
    if (reason == SB_FULL) ++pool->full_faults;
    else ++pool->invalid_faults;
    pool->faulted = true;
    pool->running = false;
    seal(pool);
    return reason;
}

sb_result_t sample_blocks_init(sample_blocks_t *pool, const sb_config_t *config)
{
    if (!pool || !config || config->stream_id == 0 || config->channel_id == 0 ||
        config->channel_id > 8) return SB_INVALID;
    unsigned width;
    if (config->sample_format == BIOIES_FORMAT_ECG24) width = 3;
    else if (config->sample_format == BIOIES_FORMAT_PPG16) width = 2;
    else return SB_INVALID;
    const unsigned limit = (BIOIES_MAX_PACKET_BYTES - BIOIES_HEADER_BYTES) / (2 + width);
    if (config->samples_per_block == 0 || config->samples_per_block > limit) return SB_INVALID;
    const sb_config_t saved = *config;
    memset(pool, 0, sizeof *pool);
    pool->config = saved;
    pool->filling = -1;
    pool->running = true;
    return SB_OK;
}

sb_result_t sample_blocks_append(sample_blocks_t *pool, uint32_t index, uint64_t tick_us, int32_t value)
{
    if (!pool) return SB_INVALID;
    if (!pool->running) { ++pool->samples_rejected; return SB_STOPPED; }
    const int32_t low = pool->config.sample_format == BIOIES_FORMAT_ECG24 ? -8388608 : -32768;
    const int32_t high = pool->config.sample_format == BIOIES_FORMAT_ECG24 ? 8388607 : 32767;
    const uint32_t step = index - pool->last_index;
    if (value < low || value > high || tick_us > INT64_MAX ||
        (pool->have_sample && (tick_us <= pool->last_tick || step == 0 || step >= UINT32_C(0x80000000)))) {
        return fail(pool, SB_INVALID);
    }
    const bool gap = pool->have_sample && step != 1;
    if (pool->filling >= 0) {
        const bioies_sample_block_t *block = &pool->slots[(uint8_t)pool->filling].block;
        if (gap || tick_us - block->first_tick_us > UINT16_MAX) seal(pool);
    }
    if (pool->filling < 0) {
        for (uint8_t i = 0; i < 2; ++i) {
            if (pool->slots[i].state == SB_FREE) { pool->filling = (int8_t)i; break; }
        }
        if (pool->filling < 0) return fail(pool, SB_FULL);
        sb_slot_t *slot = &pool->slots[(uint8_t)pool->filling];
        /* Clear only metadata; payload beyond sample_count is never read. */
        slot->block.flags = gap ? BIOIES_FLAG_GAP_BEFORE : 0;
        slot->block.stream_id = pool->config.stream_id;
        slot->block.channel_id = pool->config.channel_id;
        slot->block.sample_format = pool->config.sample_format;
        slot->block.packet_sequence = pool->next_sequence++;
        slot->block.first_sample_index = index;
        slot->block.first_tick_us = tick_us;
        slot->block.sample_count = 0;
        slot->state = SB_FILLING;
    }
    bioies_sample_block_t *block = &pool->slots[(uint8_t)pool->filling].block;
    bioies_sample_t *sample = &block->samples[block->sample_count++];
    sample->delta_us = (uint16_t)(tick_us - block->first_tick_us);
    sample->raw_value = value;
    ++pool->samples_accepted;
    pool->last_index = index;
    pool->last_tick = tick_us;
    pool->have_sample = true;
    if (block->sample_count == pool->config.samples_per_block) seal(pool);
    return SB_OK;
}

sb_result_t sample_blocks_stop(sample_blocks_t *pool)
{
    if (!pool) return SB_INVALID;
    pool->running = false;
    seal(pool);
    return SB_OK;
}

sb_result_t sample_blocks_take(sample_blocks_t *pool, sb_lease_t *lease)
{
    if (!pool || !lease) return SB_INVALID;
    for (uint8_t i = 0; i < 2; ++i) if (pool->slots[i].state == SB_COPYING) return SB_BUSY;
    if (pool->ready_count == 0) return SB_EMPTY;
    if (pool->next_generation == UINT64_MAX) return SB_INVALID;
    const uint8_t index = pool->ready[pool->ready_head];
    pool->ready_head = (pool->ready_head + 1) % 2;
    --pool->ready_count;
    sb_slot_t *slot = &pool->slots[index];
    slot->state = SB_COPYING;
    slot->generation = ++pool->next_generation;
    *lease = (sb_lease_t){pool, &slot->block, slot->generation, index};
    return SB_OK;
}

static bool valid_lease(const sample_blocks_t *pool, const sb_lease_t *lease)
{
    return lease && lease->owner == pool && lease->slot < 2 &&
        lease->block == &pool->slots[lease->slot].block &&
        pool->slots[lease->slot].state == SB_COPYING &&
        pool->slots[lease->slot].generation == lease->generation;
}

sb_result_t sample_blocks_release(sample_blocks_t *pool, const sb_lease_t *lease)
{
    if (!pool) return SB_INVALID;
    if (!valid_lease(pool, lease)) return SB_STALE;
    pool->slots[lease->slot].state = SB_FREE;
    return SB_OK;
}

sb_result_t sample_blocks_retry(sample_blocks_t *pool, const sb_lease_t *lease)
{
    if (!pool) return SB_INVALID;
    if (!valid_lease(pool, lease)) return SB_STALE;
    pool->slots[lease->slot].state = SB_READY;
    pool->ready_head = (pool->ready_head + 1) % 2;
    pool->ready[pool->ready_head] = lease->slot;
    ++pool->ready_count;
    return SB_OK;
}
