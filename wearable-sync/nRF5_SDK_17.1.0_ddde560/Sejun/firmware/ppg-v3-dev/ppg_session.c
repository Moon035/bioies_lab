#include "ppg_session.h"
#include "ppg_acquisition.h"
#include "../../../../bioies-common/firmware/acquisition_pipeline.h"
#include "../../../../bioies-common/firmware/nrf/ble_v3.h"

static acquisition_pipeline_t pipeline;
static ppg_acquisition_block_t pending;
static unsigned pending_offset;
static bool started, have_pending, published;
static uint8_t first_fault;
static volatile bool restart_requested;

static void record_fault(uint8_t reason)
{
    if (first_fault == PPG_FAULT_NONE) first_fault = reason;
    pipeline.faulted = true;
}

void ppg_session_disconnected(void) { restart_requested = true; }

bool ppg_session_restart_ready(void)
{
    return (restart_requested || ble_v3_restart_requested()) &&
        (started ? ppg_acquisition_status().settled : ble_v3_faulted());
}

uint32_t ppg_session_init(void)
{
    acquisition_pipeline_init(&pipeline);
    uint32_t result = ppg_acquisition_init();
    if (result == NRF_SUCCESS) ble_v3_clock_source(ppg_acquisition_clock);
    return result;
}

void ppg_session_poll(void)
{
    if (restart_requested) {
        if (!started) restart_requested = false;
        else {
            /* Settle DMA before reboot; never reuse a previous session's buffers. */
            if (ppg_acquisition_status().state == PPG_ACQ_FAULT)
                record_fault(PPG_FAULT_ACQUISITION);
            if (!ppg_acquisition_status().settled) {
                record_fault(PPG_FAULT_TRANSPORT);
                ppg_acquisition_abort();
                ppg_acquisition_poll();
            }
            return;
        }
    }
    uint8_t command = ble_v3_command();
    ble_v3_pump(&pipeline.tx);
    if (command == BIOIES_V3_START && !started && ble_v3_ready()) {
        sb_config_t config = {1, PPG_DMA_SAMPLES, 1, BIOIES_FORMAT_PPG16};
        started = true;
        if (!acquisition_pipeline_start(&pipeline, &config) ||
            ppg_acquisition_start() != NRF_SUCCESS) {
            record_fault(PPG_FAULT_START);
            ppg_acquisition_abort();
            acquisition_pipeline_stop(&pipeline);
            ble_v3_diagnostics(2, first_fault, pipeline.tx.high_watermark,
                               1000000u / PPG_DMA_PERIOD_US);
            ble_v3_status(BIOIES_V3_TRANSPORT_FAULT);
            return;
        }
        ble_v3_status(BIOIES_V3_RUNNING);
    }
    if (!started || published) return;
    /* Observe an acquisition fault before a later transport abort masks its source. */
    if (ppg_acquisition_status().state == PPG_ACQ_FAULT)
        record_fault(PPG_FAULT_ACQUISITION);
    if (ble_v3_faulted()) {
        record_fault(PPG_FAULT_TRANSPORT);
        ppg_acquisition_abort();
    } else if (command == BIOIES_V3_STOP && !ppg_acquisition_request_stop()) {
        record_fault(PPG_FAULT_STOP);
        ppg_acquisition_abort();
    }
    ppg_acquisition_poll();
    if (ppg_acquisition_status().state == PPG_ACQ_FAULT)
        record_fault(PPG_FAULT_ACQUISITION);
    /* Keep an unsubmitted block for diagnosis if the pipeline rejects it. */
    for (unsigned blocks = 0; blocks < PPG_DMA_SLOTS && !pipeline.faulted; ++blocks) {
        if (!have_pending) {
            have_pending = ppg_acquisition_take(&pending);
            pending_offset = 0;
        }
        if (!have_pending) break;
        for (; pending_offset < PPG_DMA_SAMPLES; ++pending_offset) {
            uint64_t index = pending.first_index + pending_offset;
            if (index > UINT32_MAX || !acquisition_pipeline_append(&pipeline,
                    (uint32_t)index, pending.first_tick_us + pending_offset * PPG_DMA_PERIOD_US,
                    pending.values[pending_offset])) {
                record_fault(PPG_FAULT_PIPELINE);
                ppg_acquisition_abort();
                break;
            }
        }
        if (pending_offset == PPG_DMA_SAMPLES) have_pending = false;
    }
    ppg_acquisition_status_t status = ppg_acquisition_status();
    if (status.state == PPG_ACQ_FAULT) record_fault(PPG_FAULT_ACQUISITION);
    ble_v3_diagnostics(2, first_fault,
                       pipeline.tx.high_watermark, 1000000u / PPG_DMA_PERIOD_US);
    if (status.state == PPG_ACQ_FAULT) pipeline.faulted = true;
    if (pipeline.faulted) {
        ppg_acquisition_abort();
        ppg_acquisition_poll();
        status = ppg_acquisition_status();
    }
    if (status.settled) {
        acquisition_pipeline_stop(&pipeline);
        (void)acquisition_pipeline_pump(&pipeline);
        bool incomplete = pipeline.faulted || have_pending || status.unaccounted_triggers ||
            status.accepted_samples != status.copied_samples ||
            status.accepted_samples != pipeline.blocks.samples_accepted;
        ble_v3_status(ble_v3_faulted() ? BIOIES_V3_TRANSPORT_FAULT : BIOIES_V3_DRAINING);
        if (!pipeline.tx.count && !pipeline.blocks.ready_count && !ble_v3_faulted()) {
            ble_v3_audit(1, pipeline.blocks.samples_accepted, pipeline.tx.accepted, incomplete);
            ble_v3_status(ble_v3_faulted() ? BIOIES_V3_TRANSPORT_FAULT : incomplete ? BIOIES_V3_INCOMPLETE : BIOIES_V3_COMPLETE);
            published = true;
        }
    }
}
