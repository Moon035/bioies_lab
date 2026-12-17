#include "acquisition_pipeline.h"
#include <string.h>

static bool fail(acquisition_pipeline_t *pipeline, pipeline_fault_t reason)
{
    if (pipeline->fault == PIPELINE_FAULT_NONE) pipeline->fault = reason;
    pipeline->faulted = true;
    acquisition_pipeline_stop(pipeline);
    return false;
}

void acquisition_pipeline_init(acquisition_pipeline_t *pipeline)
{
    memset(pipeline, 0, sizeof(*pipeline));
    tx_queue_init(&pipeline->tx);
}

bool acquisition_pipeline_start(acquisition_pipeline_t *pipeline, const sb_config_t *config)
{
    if (pipeline->tx.count || pipeline->tx.active || (pipeline->initialized &&
        (pipeline->blocks.running || pipeline->blocks.ready_count))) return false;
    if (pipeline->initialized) {
        for (unsigned i = 0; i < 2; ++i) {
            if (pipeline->blocks.slots[i].state != SB_FREE) return false;
        }
    }
    if (sample_blocks_init(&pipeline->blocks, config) != SB_OK) return false;
    tx_queue_init(&pipeline->tx);
    pipeline->initialized = true;
    pipeline->faulted = false;
    pipeline->fault = PIPELINE_FAULT_NONE;
    return true;
}

void acquisition_pipeline_stop(acquisition_pipeline_t *pipeline)
{
    if (pipeline->initialized) (void)sample_blocks_stop(&pipeline->blocks);
}

bool acquisition_pipeline_pump(acquisition_pipeline_t *pipeline)
{
    if (!pipeline->initialized) return false;
    sb_lease_t lease;
    sb_result_t result;
    while ((result = sample_blocks_take(&pipeline->blocks, &lease)) == SB_OK) {
        uint8_t bytes[BIOIES_MAX_PACKET_BYTES];
        size_t length;
        bioies_status_t encoded = bioies_encode_block(lease.block, bytes, sizeof(bytes), &length);
        tx_result_t queued = encoded == BIOIES_OK
            ? tx_queue_push(&pipeline->tx, bytes, length) : TX_INVALID;
        if (queued != TX_OK) {
            if (sample_blocks_retry(&pipeline->blocks, &lease) != SB_OK)
                return fail(pipeline, PIPELINE_FAULT_LEASE);
            /* Temporary backpressure keeps the sealed block for retry. */
            if (queued == TX_FULL) return true;
            return fail(pipeline, encoded != BIOIES_OK
                ? PIPELINE_FAULT_ENCODING : PIPELINE_FAULT_TRANSPORT);
        }
        if (sample_blocks_release(&pipeline->blocks, &lease) != SB_OK) {
            return fail(pipeline, PIPELINE_FAULT_LEASE);
        }
    }
    return result == SB_EMPTY ? true : fail(pipeline, PIPELINE_FAULT_LEASE);
}

bool acquisition_pipeline_append(acquisition_pipeline_t *pipeline, uint32_t index,
                                 uint64_t tick_us, int32_t value)
{
    if (!pipeline->initialized || pipeline->faulted) return false;
    sb_result_t appended = sample_blocks_append(&pipeline->blocks, index, tick_us, value);
    if (appended != SB_OK) {
        return fail(pipeline, appended == SB_FULL
            ? PIPELINE_FAULT_BUFFER_FULL : PIPELINE_FAULT_SAMPLE_INVALID);
    }
    return acquisition_pipeline_pump(pipeline);
}
