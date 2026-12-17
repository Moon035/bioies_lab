#ifndef BIOIES_PPG_ACQUISITION_H
#define BIOIES_PPG_ACQUISITION_H
#include <stdbool.h>
#include <stdint.h>
#include "../../../../bioies-common/firmware/ppg_dma_guard.h"

typedef enum {
    PPG_ACQ_UNINITIALIZED, PPG_ACQ_READY, PPG_ACQ_RUNNING,
    PPG_ACQ_STOPPING, PPG_ACQ_STOPPED, PPG_ACQ_FAULT
} ppg_acquisition_state_t;

typedef struct {
    int16_t values[PPG_DMA_SAMPLES];
    uint64_t first_index;
    uint64_t first_tick_us;
} ppg_acquisition_block_t;

typedef struct {
    ppg_acquisition_state_t state;
    uint64_t accepted_samples;
    uint64_t copied_samples;
    uint32_t unaccounted_triggers;
    uint64_t stop_requested_tick_us;
    uint64_t last_sample_tick_us;
    bool settled;
} ppg_acquisition_status_t;

/* Main context, after SoftDevice init. One acquisition session per boot. */
uint32_t ppg_acquisition_init(void);
uint32_t ppg_acquisition_start(void);
bool ppg_acquisition_request_stop(void);
void ppg_acquisition_poll(void);
bool ppg_acquisition_take(ppg_acquisition_block_t *block);
ppg_acquisition_status_t ppg_acquisition_status(void);
void ppg_acquisition_abort(void);
bool ppg_acquisition_clock(uint64_t *tick_us);
#endif
