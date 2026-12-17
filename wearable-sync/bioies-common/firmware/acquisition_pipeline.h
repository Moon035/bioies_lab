#ifndef BIOIES_ACQUISITION_PIPELINE_H
#define BIOIES_ACQUISITION_PIPELINE_H
#include "sample_blocks.h"
#include "tx_queue.h"

typedef enum {
    PIPELINE_FAULT_NONE, PIPELINE_FAULT_BUFFER_FULL, PIPELINE_FAULT_SAMPLE_INVALID,
    PIPELINE_FAULT_ENCODING, PIPELINE_FAULT_TRANSPORT, PIPELINE_FAULT_LEASE
} pipeline_fault_t;

typedef struct {
    sample_blocks_t blocks;
    tx_queue_t tx;
    bool initialized;
    bool faulted;
    pipeline_fault_t fault;
} acquisition_pipeline_t;

/* Fresh storage only. All APIs and transport queue calls belong to main. */
void acquisition_pipeline_init(acquisition_pipeline_t *pipeline);
bool acquisition_pipeline_start(acquisition_pipeline_t *pipeline, const sb_config_t *config);
bool acquisition_pipeline_append(acquisition_pipeline_t *pipeline, uint32_t index,
                                 uint64_t tick_us, int32_t value);
bool acquisition_pipeline_pump(acquisition_pipeline_t *pipeline);
void acquisition_pipeline_stop(acquisition_pipeline_t *pipeline);
#endif
