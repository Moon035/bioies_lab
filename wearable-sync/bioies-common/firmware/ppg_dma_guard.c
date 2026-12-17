#include "ppg_dma_guard.h"

#include <stddef.h>
#include <string.h>

static bool fail(ppg_dma_guard_t *guard)
{
    if (guard != NULL) {
        guard->faulted = true;
        guard->running = false;
    }
    return false;
}

bool ppg_dma_guard_init(ppg_dma_guard_t *guard, uint32_t initial_count)
{
    if (guard == NULL) return false;
    memset(guard, 0, sizeof(*guard));
    guard->last_trigger_count = initial_count;
    guard->initialized = true;
    guard->running = true;
    for (uint8_t i = 0; i < PPG_DMA_SLOTS; ++i) {
        guard->slots[i].state = PPG_DMA_ARMED;
        guard->slots[i].lease.slot = i;
    }
    return true;
}

bool ppg_dma_guard_done(ppg_dma_guard_t *guard, uint8_t slot, uint16_t samples,
                        uint32_t trigger_count, uint64_t last_tick_us)
{
    if (guard == NULL || !guard->initialized) return false;
    const uint64_t span = (PPG_DMA_SAMPLES - 1u) * PPG_DMA_PERIOD_US;
    if (!guard->running || guard->faulted || slot >= PPG_DMA_SLOTS ||
        slot != guard->next_done || samples != PPG_DMA_SAMPLES ||
        guard->slots[slot].state != PPG_DMA_ARMED ||
        (uint32_t)(trigger_count - guard->last_trigger_count) != PPG_DMA_SAMPLES ||
        last_tick_us < span ||
        guard->accepted_samples > UINT64_MAX - PPG_DMA_SAMPLES ||
        guard->slots[slot].lease.generation == UINT64_MAX) return fail(guard);

    if (guard->accepted_samples != 0 &&
        (last_tick_us <= guard->last_tick_us ||
         last_tick_us - guard->last_tick_us != PPG_DMA_SAMPLES * PPG_DMA_PERIOD_US))
        return fail(guard);

    ppg_dma_slot_t *current = &guard->slots[slot];
    current->lease.first_index = guard->accepted_samples;
    current->lease.first_tick_us = last_tick_us - span;
    ++current->lease.generation;
    current->state = PPG_DMA_READY;
    guard->accepted_samples += PPG_DMA_SAMPLES;
    guard->last_trigger_count = trigger_count;
    guard->last_tick_us = last_tick_us;
    guard->next_done = (uint8_t)(slot ^ 1u);

    /* Preserve this completion even if the next buffer is unavailable. */
    if (guard->slots[guard->next_done].state != PPG_DMA_ARMED) return fail(guard);
    return true;
}

bool ppg_dma_guard_take(ppg_dma_guard_t *guard, ppg_dma_lease_t *lease)
{
    if (guard == NULL || lease == NULL || !guard->initialized) return false;
    ppg_dma_slot_t *oldest = NULL;
    for (uint8_t i = 0; i < PPG_DMA_SLOTS; ++i) {
        ppg_dma_slot_t *slot = &guard->slots[i];
        if (slot->state == PPG_DMA_COPYING) return false;
        if (slot->state == PPG_DMA_READY &&
            (oldest == NULL || slot->lease.first_index < oldest->lease.first_index))
            oldest = slot;
    }
    if (oldest == NULL) return false;
    oldest->state = PPG_DMA_COPYING;
    *lease = oldest->lease;
    return true;
}

bool ppg_dma_guard_release(ppg_dma_guard_t *guard, const ppg_dma_lease_t *lease)
{
    if (guard == NULL || lease == NULL || !guard->initialized) return false;
    if (lease->slot >= PPG_DMA_SLOTS) return fail(guard);
    ppg_dma_slot_t *slot = &guard->slots[lease->slot];
    if (slot->state != PPG_DMA_COPYING ||
        lease->generation != slot->lease.generation ||
        lease->first_index != slot->lease.first_index ||
        lease->first_tick_us != slot->lease.first_tick_us) return fail(guard);
    slot->state = PPG_DMA_FREE;
    guard->copied_samples += PPG_DMA_SAMPLES;
    return true;
}

bool ppg_dma_guard_rearm(ppg_dma_guard_t *guard, uint8_t slot)
{
    if (guard == NULL || !guard->initialized) return false;
    if (!guard->running || guard->faulted || slot >= PPG_DMA_SLOTS ||
        guard->slots[slot].state != PPG_DMA_FREE) return fail(guard);
    guard->slots[slot].state = PPG_DMA_ARMED;
    return true;
}

bool ppg_dma_guard_stop(ppg_dma_guard_t *guard, uint32_t final_trigger_count)
{
    if (guard == NULL || !guard->initialized) return false;
    guard->running = false;
    guard->unaccounted_triggers = final_trigger_count - guard->last_trigger_count;
    if (guard->unaccounted_triggers != 0) return fail(guard);
    return !guard->faulted;
}
