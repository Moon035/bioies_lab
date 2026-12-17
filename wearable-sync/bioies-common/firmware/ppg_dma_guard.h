#ifndef BIOIES_PPG_DMA_GUARD_H
#define BIOIES_PPG_DMA_GUARD_H

#include <stdbool.h>
#include <stdint.h>
#include "acquisition_config.h"

#define PPG_DMA_SLOTS 2u
#define PPG_DMA_SAMPLES BIOIES_PPG_BLOCK_SAMPLES
#define PPG_DMA_PERIOD_US BIOIES_PPG_PERIOD_US

typedef enum {
    PPG_DMA_ARMED, PPG_DMA_READY, PPG_DMA_COPYING, PPG_DMA_FREE
} ppg_dma_state_t;

typedef struct {
    uint64_t first_index;
    uint64_t first_tick_us;
    uint64_t generation;
    uint8_t slot;
} ppg_dma_lease_t;

typedef struct {
    ppg_dma_state_t state;
    ppg_dma_lease_t lease;
} ppg_dma_slot_t;

typedef struct {
    ppg_dma_slot_t slots[PPG_DMA_SLOTS];
    uint64_t accepted_samples;
    uint64_t copied_samples;
    uint64_t last_tick_us;
    uint32_t last_trigger_count;
    uint32_t unaccounted_triggers;
    uint8_t next_done;
    bool initialized;
    bool running;
    bool faulted;
} ppg_dma_guard_t;

/* Serialize every call. Init only after both DMA buffers are queued, triggers off. */
bool ppg_dma_guard_init(ppg_dma_guard_t *guard, uint32_t initial_count);
/* The snapshot must pair the hardware trigger counter and captured last tick. */
bool ppg_dma_guard_done(ppg_dma_guard_t *guard, uint8_t slot, uint16_t samples,
                        uint32_t trigger_count, uint64_t last_tick_us);
/* Keep the lease until its raw DMA data has been copied into owned storage. */
bool ppg_dma_guard_take(ppg_dma_guard_t *guard, ppg_dma_lease_t *lease);
bool ppg_dma_guard_release(ppg_dma_guard_t *guard, const ppg_dma_lease_t *lease);
/* Commit only after the SDK accepts requeueing this FREE buffer. */
bool ppg_dma_guard_rearm(ppg_dma_guard_t *guard, uint8_t slot);
/* Disable triggers and settle DMA/IRQs first. Partial blocks fail closed. */
bool ppg_dma_guard_stop(ppg_dma_guard_t *guard, uint32_t final_trigger_count);

#endif
