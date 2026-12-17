#include "ecg_session.h"
#include "acquisition_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint64_t now, captured;
static uint32_t events;
static uint32_t read_event;
static uint64_t read_tick;
static uint8_t frame[9];
static bool enabled, pending, done, awake, stopped, cancelled;
static bool wake_ok = true, read_ok = true, snapshot_ok = true;
static bool clock_ok = true, capture_ok = true;
static bool clock_now(uint64_t *tick) { *tick = now; return clock_ok; }
static uint32_t enable(bool on) {
    if (on && !capture_ok) return 8;
    enabled = on; return 0;
}
static uint32_t count(void) { return events; }
static bool snapshot(uint32_t *event, uint64_t *tick) { *event = events; *tick = captured; return snapshot_ok; }
static void wake_service(bool on) { awake = on; }
static bool wake_sensor(void) { stopped = false; return wake_ok; }
static void stop_sensor(void) { stopped = true; }
static uint32_t read_begin(void) {
    if (!read_ok) return 1;
    read_event = events; read_tick = now;
    pending = true; done = false; return 0;
}
static bool read_pending(void) { return pending; }
static bool read_take(uint8_t sample[9], uint32_t *event, uint64_t *finished) {
    if (!pending || !done) return false;
    *event = read_event; *finished = read_tick;
    memcpy(sample, frame, sizeof(frame)); pending = false; return true;
}
static void cancel(void) { pending = false; cancelled = true; }
static const ecg_port_t port = {clock_now, enable, count, snapshot, wake_service,
    wake_sensor, stop_sensor, read_begin, read_pending, read_take, cancel};
static void init(ecg_session_t *s) {
    now = 1000; events = 0; pending = done = enabled = awake = stopped = cancelled = false;
    wake_ok = read_ok = snapshot_ok = clock_ok = capture_ok = true;
    memset(frame, 0, sizeof(frame)); frame[0] = 0xC0; frame[5] = 42;
    ecg_session_init(s, &port); assert(ecg_session_start(s)); assert(enabled && awake);
}
static void event(void) {
    assert(enabled); now += BIOIES_ECG_PERIOD_US; captured = now; events++;
}
static void sample(ecg_session_t *s) {
    event(); ecg_session_on_drdy(s); assert(pending);
    assert(!ecg_session_poll(s, false, false));
    done = true; now += 50; assert(ecg_session_poll(s, false, false));
}
static void drain(ecg_session_t *s) {
    for (int i = 0; i < TX_QUEUE_CAPACITY + 4; ++i) {
        tx_lease_t lease;
        if (tx_queue_begin(&s->pipeline.tx, &lease) == TX_OK)
            assert(tx_queue_finish(&s->pipeline.tx, &lease, TX_ACCEPTED) == TX_OK);
        ecg_session_pump(s);
    }
    assert(s->state == ECG_COMPLETE && stopped && !awake && !enabled);
}
static void reject_frame(ecg_session_t *s) {
    event(); ecg_session_on_drdy(s); done = true;
    assert(!ecg_session_poll(s, false, false));
    assert(s->fault == ECG_FAULT_READ && s->invalid_frames == 1);
    assert(s->pipeline.blocks.samples_accepted == 0 && s->completed_count == 0);
    assert(memcmp(s->last_frame, frame, sizeof(frame)) == 0);
    drain(s);
}
int main(void) {
    ecg_session_t s;
    /* One second at 500 Hz yields 25 packets with unchanged sample ticks. */
    init(&s);
    unsigned packets = 0;
    for (unsigned i = 0; i < 500; ++i) {
        now = 1000 + (uint64_t)(i + 1) * 2000;
        captured = now; events++; ecg_session_on_drdy(&s);
        read_tick = now + 100; now = read_tick; done = true;
        assert(ecg_session_poll(&s, false, false));
        ecg_session_pump(&s);
        tx_lease_t lease;
        if (tx_queue_begin(&s.pipeline.tx, &lease) == TX_OK) {
            bioies_sample_block_t block;
            assert(bioies_decode_block(lease.bytes, lease.length, &block) == BIOIES_OK);
            assert(block.sample_count == 20 && lease.length == 132);
            for (unsigned j = 0; j < 20; ++j) assert(block.samples[j].delta_us == j * 2000);
            packets++;
            assert(tx_queue_finish(&s.pipeline.tx, &lease, TX_ACCEPTED) == TX_OK);
        }
    }
    assert(packets == 25 && s.pipeline.blocks.samples_accepted == 500);
    ecg_session_poll(&s, true, false); drain(&s);
    /* Sustained blocked transport reports capacity exhaustion explicitly. */
    init(&s);
    for (unsigned i = 0; i < (TX_QUEUE_CAPACITY + 2u) * BIOIES_ECG_BLOCK_SAMPLES; ++i)
        sample(&s);
    event(); ecg_session_on_drdy(&s); done = true;
    assert(!ecg_session_poll(&s, false, false));
    assert(s.fault == ECG_FAULT_BUFFER_FULL);
    assert(s.pipeline.fault == PIPELINE_FAULT_BUFFER_FULL);
    drain(&s);
    /* Completion must precede the rate-derived deadline. */
    init(&s); event(); ecg_session_on_drdy(&s);
    read_tick += BIOIES_ECG_READ_TIMEOUT_US - 1; now = read_tick; done = true;
    assert(ecg_session_poll(&s, false, false) && s.fault == ECG_FAULT_NONE);
    ecg_session_poll(&s, true, false); drain(&s);
    init(&s); event(); ecg_session_on_drdy(&s);
    read_tick += BIOIES_ECG_READ_TIMEOUT_US; now = read_tick; done = true;
    assert(!ecg_session_poll(&s, false, false) && s.fault == ECG_FAULT_READ);
    drain(&s);
    init(&s); for (int i = 0; i < 25; ++i) sample(&s);
    ecg_session_poll(&s, true, false); drain(&s);
    assert(s.fault == ECG_FAULT_NONE && s.pipeline.blocks.samples_accepted == 25);
    assert(!ecg_session_start(&s));

    /* Fixed status bits reject malformed frames before accepting a value. */
    for (unsigned bit = 0; bit < 4; ++bit) {
        init(&s); frame[0] ^= (uint8_t)(1u << (bit + 4)); reject_frame(&s);
    }
    for (unsigned bit = 0; bit < 13; ++bit) {
        init(&s);
        if (bit < 8) frame[2] |= (uint8_t)(1u << bit);
        else frame[1] |= (uint8_t)(1u << (bit - 8));
        reject_frame(&s);
    }

    /* Lead-off and GPIO status may change without corrupting a frame. */
    for (unsigned variable = 0; variable < 128; ++variable) {
        init(&s);
        uint32_t status = 0xC00000u | (variable << 13);
        frame[0] = (uint8_t)(status >> 16); frame[1] = (uint8_t)(status >> 8);
        sample(&s);
        assert(s.fault == ECG_FAULT_NONE && s.invalid_frames == 0);
        assert(s.pipeline.blocks.samples_accepted == 1);
        assert(memcmp(s.last_frame, frame, sizeof(frame)) == 0);
        ecg_session_poll(&s, true, false); drain(&s);
    }

    /* The IRQ collection path also rejects corruption before another read. */
    init(&s); event(); ecg_session_on_drdy(&s); done = true; frame[0] = 0;
    event(); ecg_session_on_drdy(&s);
    assert(s.fault == ECG_FAULT_READ && s.invalid_frames == 1 && !pending);
    assert(s.irq_reads_started == 1 && s.completed_count == 0);
    ecg_session_poll(&s, false, false); drain(&s);

    /* Main polling never initiates acquisition. */
    init(&s); event(); ecg_session_poll(&s, false, false); assert(!pending);
    now += 17; ecg_session_on_drdy(&s);
    assert(pending && s.irq_reads_started == 1 && s.max_read_start_delay_us == 17);
    ecg_session_on_drdy(&s); assert(s.irq_reads_started == 1 && s.fault == ECG_FAULT_NONE);
    done = true; assert(ecg_session_poll(&s, false, false));
    ecg_session_on_drdy(&s); assert(!pending && s.irq_reads_started == 1);
    ecg_session_poll(&s, true, false); drain(&s);
    ecg_session_on_drdy(&s); assert(!pending && s.irq_reads_started == 1);

    /* A completed SPI result survives a delayed main loop and the next edge. */
    init(&s); event(); ecg_session_on_drdy(&s); done = true;
    event(); ecg_session_on_drdy(&s); assert(s.fault == ECG_FAULT_NONE);
    done = true;
    assert(ecg_session_poll(&s, false, false));
    ecg_session_poll(&s, true, false); drain(&s);
    assert(s.pipeline.blocks.samples_accepted == 2 && s.irq_reads_started == 2);

    init(&s);
    for (int i = 0; i < 10; ++i) { event(); ecg_session_on_drdy(&s); done = true; }
    assert(s.fault == ECG_FAULT_NONE && s.completed_count == 9);
    ecg_session_poll(&s, true, false); drain(&s);
    assert(s.pipeline.blocks.samples_accepted == 10 && s.fault == ECG_FAULT_NONE);

    /* Completed-at time, not consumer time, determines read timeout. */
    init(&s); event(); ecg_session_on_drdy(&s); done = true; now += 3500;
    assert(ecg_session_poll(&s, false, false) && s.fault == ECG_FAULT_NONE);
    ecg_session_poll(&s, true, false); drain(&s);

    /* Real in-flight overlap and bounded staging overflow still fail. */
    init(&s); event(); ecg_session_on_drdy(&s); event(); ecg_session_on_drdy(&s);
    assert(s.fault == ECG_FAULT_READ);
    ecg_session_poll(&s, false, false); drain(&s);
    init(&s);
    for (int i = 0; i < ECG_COMPLETED_CAPACITY + 2; ++i) {
        event(); ecg_session_on_drdy(&s); done = true;
    }
    assert(s.fault == ECG_FAULT_SAMPLE_QUEUE);
    ecg_session_poll(&s, false, false); drain(&s);

    init(&s); sample(&s); ecg_session_disconnected(&s);
    assert(!ecg_session_restart_ready(&s));
    ecg_session_poll(&s, false, false);
    assert(ecg_session_restart_ready(&s));
    drain(&s);
    assert(s.fault == ECG_FAULT_TRANSPORT);

    init(&s); event(); event(); ecg_session_on_drdy(&s);
    assert(!pending && s.fault == ECG_FAULT_READ);
    ecg_session_poll(&s, false, false); drain(&s);

    init(&s); event(); now += BIOIES_ECG_READ_TIMEOUT_US; ecg_session_on_drdy(&s);
    assert(!pending && s.fault == ECG_FAULT_READ);
    ecg_session_poll(&s, false, false); drain(&s);

    init(&s); event(); read_ok = false; ecg_session_on_drdy(&s);
    assert(!pending && s.fault == ECG_FAULT_READ);
    ecg_session_poll(&s, false, false); drain(&s);

    init(&s); event(); snapshot_ok = false; ecg_session_on_drdy(&s);
    assert(!pending && s.fault == ECG_FAULT_CAPTURE);
    ecg_session_poll(&s, false, false); drain(&s);

    init(&s); now += 100000; ecg_session_poll(&s, false, false); drain(&s);
    assert(s.fault == ECG_FAULT_NO_SAMPLE);
    init(&s); sample(&s); now += 100000; ecg_session_poll(&s, false, false); drain(&s);
    assert(s.fault == ECG_FAULT_NO_SAMPLE);

    init(&s); sample(&s); event(); ecg_session_poll(&s, true, false); drain(&s);
    assert(s.fault == ECG_FAULT_STOP_COUNT && s.final_event == 2);

    init(&s); event(); ecg_session_on_drdy(&s);
    ecg_session_poll(&s, true, false); assert(s.state == ECG_STOPPING && !enabled);
    ecg_session_on_drdy(&s); assert(s.irq_reads_started == 1);
    done = true; now += 100; ecg_session_poll(&s, false, false); drain(&s);
    assert(s.fault == ECG_FAULT_NONE && s.pipeline.blocks.samples_accepted == 1);

    init(&s); event(); ecg_session_on_drdy(&s);
    now += BIOIES_ECG_READ_TIMEOUT_US; ecg_session_poll(&s, false, false); drain(&s);
    assert(s.fault == ECG_FAULT_READ && cancelled);

    init(&s); sample(&s); ecg_session_poll(&s, false, true); drain(&s);
    assert(s.fault == ECG_FAULT_TRANSPORT);
    ecg_session_init(&s, &port); wake_ok = false;
    assert(!ecg_session_start(&s)); drain(&s);
    assert(s.fault == ECG_FAULT_START);
    ecg_session_init(&s, &port); wake_ok = true; clock_ok = false;
    assert(!ecg_session_start(&s)); drain(&s);
    assert(s.fault == ECG_FAULT_START_CLOCK);
    ecg_session_init(&s, &port); clock_ok = true; capture_ok = false;
    assert(!ecg_session_start(&s)); drain(&s);
    assert(s.fault == ECG_FAULT_START_CAPTURE);
    ecg_session_init(&s, &port); capture_ok = true; s.pipeline.tx.active = true;
    assert(!ecg_session_start(&s));
    assert(s.fault == ECG_FAULT_START_PIPELINE);
    puts("ECG session: PASS (frame integrity, variable status, IRQ start, latency, duplicate/late IRQ, overrun, missed edge, read failure, snapshot failure, stop, timeout, disconnect)");
}
