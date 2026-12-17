#ifndef BIOIES_ECG_SESSION_H
#define BIOIES_ECG_SESSION_H
#include "acquisition_guard.h"
#include "acquisition_pipeline.h"

typedef enum { ECG_READY, ECG_RUNNING, ECG_STOPPING, ECG_DRAINING, ECG_COMPLETE } ecg_state_t;
typedef enum {
    ECG_FAULT_NONE, ECG_FAULT_CLOCK, ECG_FAULT_START, ECG_FAULT_NO_SAMPLE,
    ECG_FAULT_READ, ECG_FAULT_CAPTURE, ECG_FAULT_PIPELINE,
    ECG_FAULT_STOP_COUNT, ECG_FAULT_TRANSPORT, ECG_FAULT_SAMPLE_QUEUE,
    ECG_FAULT_START_PIPELINE, ECG_FAULT_START_CLOCK, ECG_FAULT_START_CAPTURE,
    ECG_FAULT_START_SPI, ECG_FAULT_START_ID, ECG_FAULT_START_CONFIG,
    ECG_FAULT_START_WAKE,
    ECG_FAULT_BUFFER_FULL, ECG_FAULT_SAMPLE_INVALID, ECG_FAULT_ENCODING,
    ECG_FAULT_PACKET_QUEUE, ECG_FAULT_BUFFER_LEASE
} ecg_fault_t;

/* Clock, capture and read_begin also run in DRDY IRQ context. */
typedef struct {
    bool (*clock)(uint64_t *);
    uint32_t (*capture_enable)(bool);
    uint32_t (*capture_count)(void);
    bool (*capture_snapshot)(uint32_t *, uint64_t *);
    void (*service_wake)(bool);
    bool (*sensor_wake)(void);
    void (*sensor_stop)(void);
    uint32_t (*read_begin)(void);
    bool (*read_pending)(void);
    bool (*read_take)(uint8_t [9], uint32_t *, uint64_t *);
    void (*read_cancel)(void);
} ecg_port_t;

enum { ECG_COMPLETED_CAPACITY = 16 };
typedef struct { acquisition_stamp_t stamp; int32_t value; } ecg_completed_t;

typedef struct {
    acquisition_pipeline_t pipeline;
    acquisition_guard_t acquisition;
    const ecg_port_t *port;
    ecg_state_t state;
    ecg_fault_t fault;
    uint32_t first_event, final_event;
    uint64_t progress_us;
    uint64_t max_read_start_delay_us;
    uint32_t irq_reads_started;
    uint32_t invalid_frames;
    uint8_t last_frame[9];
    ecg_completed_t completed[ECG_COMPLETED_CAPACITY];
    unsigned completed_head, completed_count;
    volatile bool restart_requested;
} ecg_session_t;

void ecg_session_init(ecg_session_t *session, const ecg_port_t *port);
bool ecg_session_start(ecg_session_t *session);
/* Serialize main session operations against DRDY; keep SPI completion enabled. */
void ecg_session_on_drdy(ecg_session_t *session);
/* Freeze the capture boundary before examining pending reads on STOP. */
bool ecg_session_poll(ecg_session_t *session, bool stop, bool transport_fault);
void ecg_session_pump(ecg_session_t *session);
void ecg_session_disconnected(ecg_session_t *session);
bool ecg_session_restart_ready(const ecg_session_t *session);
#endif
