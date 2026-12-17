#include "../../nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ppg-v3-dev/ppg_session.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static ppg_acquisition_status_t acquisition;
static uint8_t request, published_status;
static bool disconnected, blocked;
static unsigned available;
static uint64_t audit_samples, audit_packets;
static bool audit_fault;
static unsigned received_packets;
static uint8_t diagnostic_fault;
bool ppg_acquisition_clock(uint64_t *tick) { *tick = 100; return true; }
void ble_v3_clock_source(bool (*read_tick)(uint64_t *)) { assert(read_tick != NULL); }

uint32_t ppg_acquisition_init(void) { acquisition.state = PPG_ACQ_READY; return 0; }
uint32_t ppg_acquisition_start(void) { acquisition.state = PPG_ACQ_RUNNING; return 0; }
bool ppg_acquisition_request_stop(void) { acquisition.state = PPG_ACQ_STOPPING; return true; }
void ppg_acquisition_abort(void) { acquisition.state = PPG_ACQ_FAULT; }
void ppg_acquisition_poll(void) {
    if (acquisition.state == PPG_ACQ_STOPPED || acquisition.state == PPG_ACQ_FAULT)
        acquisition.settled = true;
}
ppg_acquisition_status_t ppg_acquisition_status(void) { return acquisition; }
bool ppg_acquisition_take(ppg_acquisition_block_t *block) {
    if (!available) return false;
    --available;
    block->first_index = acquisition.copied_samples;
    block->first_tick_us = (block->first_index + 1u) * 10000u;
    for (unsigned i = 0; i < 4; ++i) block->values[i] = (int16_t)(block->first_index + i);
    acquisition.copied_samples += 4;
    return true;
}
uint8_t ble_v3_command(void) { uint8_t result = request; request = 0; return result; }
bool ble_v3_ready(void) { return !disconnected; }
bool ble_v3_faulted(void) { return disconnected; }
bool ble_v3_restart_requested(void) { return disconnected; }
void ble_v3_status(uint8_t status) { published_status = status; }
void ble_v3_diagnostics(uint8_t sensor, uint8_t fault, uint8_t queue, uint16_t rate) {
    diagnostic_fault = fault;
    (void)queue; assert(sensor == 2 && rate == 100);
}
void ble_v3_audit(uint32_t stream, uint64_t samples, uint64_t packets, bool faulted) {
    assert(stream == 1);
    audit_samples = samples; audit_packets = packets; audit_fault = faulted;
}
void ble_v3_pump(tx_queue_t *queue) {
    if (blocked || disconnected) return;
    tx_lease_t lease;
    if (tx_queue_begin(queue, &lease) == TX_OK) {
        bioies_sample_block_t block;
        assert(bioies_decode_block(lease.bytes, lease.length, &block) == BIOIES_OK);
        assert(block.sample_format == BIOIES_FORMAT_PPG16 && block.sample_count == 4);
        assert(block.packet_sequence == received_packets);
        assert(block.first_sample_index == received_packets * 4u);
        for (unsigned i = 0; i < 4; ++i) {
            assert(block.samples[i].delta_us == i * 10000u);
            assert(block.samples[i].raw_value == (int32_t)(received_packets * 4u + i));
        }
        assert(tx_queue_finish(queue, &lease, TX_ACCEPTED) == TX_OK);
        ++received_packets;
    }
}
static void complete_block(void) { ++available; acquisition.accepted_samples += 4; }

int main(int argc, char **argv) {
    assert(argc == 2);
    int scenario = atoi(argv[1]);
    assert(ppg_session_init() == 0);
    if (scenario == 4) {
        ppg_session_disconnected();
        ppg_session_poll();
        assert(!ppg_session_restart_ready());
    }
    request = 1; ppg_session_poll(); assert(published_status == 2);
    if (scenario == 0) {
        for (unsigned i = 0; i < 10; ++i) { complete_block(); ppg_session_poll(); }
        request = 2; ppg_session_poll();
        assert(acquisition.state == PPG_ACQ_STOPPING);
        complete_block(); acquisition.state = PPG_ACQ_STOPPED;
        ppg_session_poll(); ppg_session_poll();
        assert(published_status == 6 && !audit_fault);
        assert(audit_samples == 44 && audit_packets == 11 && received_packets == 11);
        assert(diagnostic_fault == PPG_FAULT_NONE && !ppg_session_restart_ready());
        ppg_session_disconnected(); ppg_session_poll();
        assert(ppg_session_restart_ready());
    } else if (scenario == 1) {
        blocked = true;
        for (unsigned i = 0; i < 12 && !pipeline.faulted; ++i) {
            complete_block(); ppg_session_poll();
        }
        assert(pipeline.faulted && acquisition.state == PPG_ACQ_FAULT);
        blocked = false;
        for (unsigned i = 0; i < 20; ++i) ppg_session_poll();
        assert(published_status == 5 && audit_fault);
        assert(diagnostic_fault == PPG_FAULT_PIPELINE);
    } else if (scenario == 2) {
        complete_block(); ppg_session_poll(); disconnected = true;
        ppg_session_poll();
        assert(published_status == 4 && acquisition.state == PPG_ACQ_FAULT);
        assert(!published);
        assert(diagnostic_fault == PPG_FAULT_TRANSPORT);
        ppg_session_poll();
        assert(diagnostic_fault == PPG_FAULT_TRANSPORT);
        ppg_session_disconnected(); ppg_session_poll();
        assert(ppg_session_restart_ready());
    } else if (scenario == 4) {
        complete_block(); ppg_session_poll();
        assert(acquisition.state == PPG_ACQ_RUNNING && !ppg_session_restart_ready());
        ppg_session_disconnected();
        assert(!ppg_session_restart_ready());
        ppg_session_poll();
        assert(ppg_session_restart_ready() && first_fault == PPG_FAULT_TRANSPORT);
    } else if (scenario == 5) {
        acquisition.state = PPG_ACQ_FAULT;
        disconnected = true;
        ppg_session_poll();
        assert(diagnostic_fault == PPG_FAULT_ACQUISITION);
        ppg_session_poll();
        assert(diagnostic_fault == PPG_FAULT_ACQUISITION);
    } else {
        complete_block(); ppg_session_poll();
        acquisition.accepted_samples += 4;
        acquisition.state = PPG_ACQ_STOPPED;
        ppg_session_poll(); ppg_session_poll();
        assert(published_status == 5 && audit_fault);
    }
    printf("PPG session scenario %d: PASS\n", scenario);
    return 0;
}
