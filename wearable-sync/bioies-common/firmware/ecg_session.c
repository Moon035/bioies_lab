#include "ecg_session.h"
#include "acquisition_config.h"
#include <string.h>

#define ECG_PROGRESS_TIMEOUT_US 100000u
#define ECG_READ_TIMEOUT_US BIOIES_ECG_READ_TIMEOUT_US

static void fail(ecg_session_t *s, ecg_fault_t reason)
{
    if (s->fault == ECG_FAULT_NONE) s->fault = reason;
    s->pipeline.faulted = true;
}

static void pipeline_failed(ecg_session_t *s)
{
    ecg_fault_t reason = ECG_FAULT_PIPELINE;
    switch (s->pipeline.fault) {
    case PIPELINE_FAULT_BUFFER_FULL: reason = ECG_FAULT_BUFFER_FULL; break;
    case PIPELINE_FAULT_SAMPLE_INVALID: reason = ECG_FAULT_SAMPLE_INVALID; break;
    case PIPELINE_FAULT_ENCODING: reason = ECG_FAULT_ENCODING; break;
    case PIPELINE_FAULT_TRANSPORT: reason = ECG_FAULT_PACKET_QUEUE; break;
    case PIPELINE_FAULT_LEASE: reason = ECG_FAULT_BUFFER_LEASE; break;
    default: break;
    }
    fail(s, reason);
}

void ecg_session_disconnected(ecg_session_t *s) { s->restart_requested = true; }

bool ecg_session_restart_ready(const ecg_session_t *s)
{
    return s->restart_requested && s->state != ECG_READY &&
        s->state != ECG_RUNNING && s->state != ECG_STOPPING && !s->port->read_pending();
}

/* GPIOTE IRQ and main are serialized by the adapter. No BLE or encoding here. */
static bool collect_completed(ecg_session_t *s)
{
    uint8_t sample[9];
    uint32_t event;
    uint64_t finished;
    if (!s->port->read_take(sample, &event, &finished)) return false;
    memcpy(s->last_frame, sample, sizeof(s->last_frame));
    uint32_t status = ((uint32_t)sample[0] << 16) | ((uint32_t)sample[1] << 8) | sample[2];
    /* ADS1292 status: 1100, variable lead-off/GPIO bits, then 13 zero bits. */
    if ((status & 0xF01FFFu) != 0xC00000u) {
        ++s->invalid_frames;
        fail(s, ECG_FAULT_READ);
        return false;
    }
    acquisition_stamp_t stamp;
    if (!acquisition_guard_complete(&s->acquisition, event, finished, &stamp)) {
        fail(s, ECG_FAULT_READ);
        return false;
    }
    if (s->completed_count == ECG_COMPLETED_CAPACITY) {
        fail(s, ECG_FAULT_SAMPLE_QUEUE);
        return false;
    }
    uint32_t raw = ((uint32_t)sample[3] << 16) | ((uint32_t)sample[4] << 8) | sample[5];
    int32_t value = raw & 0x800000u ? (int32_t)raw - 0x1000000 : (int32_t)raw;
    unsigned slot = (s->completed_head + s->completed_count) % ECG_COMPLETED_CAPACITY;
    s->completed[slot] = (ecg_completed_t){stamp, value};
    ++s->completed_count;
    s->progress_us = stamp.tick_us;
    return true;
}

void ecg_session_init(ecg_session_t *s, const ecg_port_t *port)
{
    memset(s, 0, sizeof(*s));
    s->port = port;
    acquisition_pipeline_init(&s->pipeline);
}

bool ecg_session_start(ecg_session_t *s)
{
    if (s->state != ECG_READY) return false;
    const sb_config_t config = {1, BIOIES_ECG_BLOCK_SAMPLES, 1, BIOIES_FORMAT_ECG24};
    if (!acquisition_pipeline_start(&s->pipeline, &config)) {
        fail(s, ECG_FAULT_START_PIPELINE);
        s->state = ECG_DRAINING;
        return false;
    }
    s->first_event = s->port->capture_count();
    (void)acquisition_guard_init(&s->acquisition, s->first_event, ECG_READ_TIMEOUT_US);
    s->state = ECG_RUNNING;
    if (!s->port->clock(&s->progress_us)) {
        fail(s, ECG_FAULT_START_CLOCK);
        (void)ecg_session_poll(s, true, false);
        return false;
    }
    if (s->port->capture_enable(true) != 0) {
        fail(s, ECG_FAULT_START_CAPTURE);
        (void)ecg_session_poll(s, true, false);
        return false;
    }
    /* Keep wakeups active even when DRDY disappears. */
    s->port->service_wake(true);
    if (!s->port->sensor_wake()) {
        fail(s, ECG_FAULT_START);
        (void)ecg_session_poll(s, true, false);
        return false;
    }
    return true;
}

void ecg_session_pump(ecg_session_t *s)
{
    if (!s->pipeline.initialized) return;
    if (!acquisition_pipeline_pump(&s->pipeline)) pipeline_failed(s);
    if (s->state == ECG_DRAINING && !s->pipeline.tx.count &&
        !s->pipeline.blocks.ready_count) s->state = ECG_COMPLETE;
}

void ecg_session_on_drdy(ecg_session_t *s)
{
    if (s->state != ECG_RUNNING || s->fault != ECG_FAULT_NONE) return;
    /* Preserve the previous result before starting another SPI transfer. */
    (void)collect_completed(s);
    if (s->fault != ECG_FAULT_NONE) return;
    uint32_t event;
    uint64_t tick, now;
    if (!s->port->capture_snapshot(&event, &tick)) {
        fail(s, ECG_FAULT_CAPTURE);
        return;
    }
    /* A deferred IRQ may describe an already consumed or pending edge. */
    if (event == s->acquisition.last_count ||
        (s->acquisition.busy && event == s->acquisition.pending.event_count)) return;
    if (s->port->read_pending() ||
        !acquisition_guard_begin(&s->acquisition, event, tick) ||
        !s->port->clock(&now) || now < tick || now - tick >= ECG_READ_TIMEOUT_US) {
        fail(s, ECG_FAULT_READ);
        return;
    }
    if (s->port->read_begin() != 0) {
        fail(s, ECG_FAULT_READ);
        return;
    }
    /* Request latency, not the first physical SCK edge. */
    uint64_t delay = now - tick;
    if (delay > s->max_read_start_delay_us) s->max_read_start_delay_us = delay;
    s->irq_reads_started++;
}

bool ecg_session_poll(ecg_session_t *s, bool stop, bool transport_fault)
{
    if (s->restart_requested && s->state == ECG_READY) s->restart_requested = false;
    if (s->state != ECG_RUNNING && s->state != ECG_STOPPING) { ecg_session_pump(s); return false; }
    uint64_t now = 0;
    bool accepted = false;
    (void)collect_completed(s);
    if (transport_fault || s->restart_requested) fail(s, ECG_FAULT_TRANSPORT);
    if (!s->port->clock(&now) || now < s->progress_us) fail(s, ECG_FAULT_CLOCK);
    else if (now - s->progress_us >= ECG_PROGRESS_TIMEOUT_US) fail(s, ECG_FAULT_NO_SAMPLE);
    bool ending = stop || s->fault != ECG_FAULT_NONE || s->state == ECG_STOPPING;
    if (ending && s->state != ECG_STOPPING) {
        if (s->port->capture_enable(false) != 0) fail(s, ECG_FAULT_CAPTURE);
        s->final_event = s->port->capture_count();
        s->state = ECG_STOPPING;
    }
    if (s->port->read_pending() && !acquisition_guard_poll(&s->acquisition, now))
        fail(s, ECG_FAULT_READ);
    while (s->completed_count && !s->pipeline.faulted) {
        const ecg_completed_t *item = &s->completed[s->completed_head];
        if (!acquisition_pipeline_append(&s->pipeline,
                item->stamp.event_count - s->first_event - 1u, item->stamp.tick_us, item->value)) {
            pipeline_failed(s);
            break;
        }
        accepted = true;
        s->completed_head = (s->completed_head + 1) % ECG_COMPLETED_CAPACITY;
        --s->completed_count;
    }
    if (ending || s->fault != ECG_FAULT_NONE) {
        if (!ending) {
            if (s->port->capture_enable(false) != 0) fail(s, ECG_FAULT_CAPTURE);
            s->final_event = s->port->capture_count();
        }
        if (s->port->read_pending() && s->fault == ECG_FAULT_NONE) return accepted;
        /* A pending or unread conversion is incomplete, never a clean audit. */
        if (s->port->read_pending()) { s->port->read_cancel(); fail(s, ECG_FAULT_STOP_COUNT); }
        if (s->final_event - s->first_event != s->pipeline.blocks.samples_accepted)
            fail(s, ECG_FAULT_STOP_COUNT);
        s->port->sensor_stop();
        s->port->service_wake(false);
        acquisition_pipeline_stop(&s->pipeline);
        s->state = ECG_DRAINING;
    }
    ecg_session_pump(s);
    return accepted;
}
