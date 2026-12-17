#ifndef BIOIES_TX_QUEUE_H
#define BIOIES_TX_QUEUE_H

#include "stream_protocol.h"
#include <stdbool.h>

/* Override per firmware target; PPG retains its original allocation. */
#ifndef BIOIES_TX_QUEUE_CAPACITY
#define BIOIES_TX_QUEUE_CAPACITY 8
#endif
enum { TX_QUEUE_CAPACITY = BIOIES_TX_QUEUE_CAPACITY };
_Static_assert(TX_QUEUE_CAPACITY > 0 && TX_QUEUE_CAPACITY <= 255,
               "TX queue capacity must fit its indices and diagnostics");
typedef enum { TX_OK, TX_EMPTY, TX_FULL, TX_BUSY, TX_BLOCKED, TX_FAULT, TX_INVALID, TX_STALE } tx_result_t;
typedef enum { TX_ACCEPTED, TX_NO_RESOURCES, TX_FATAL } tx_outcome_t;

typedef struct { uint8_t bytes[BIOIES_MAX_PACKET_BYTES]; uint16_t length; } tx_packet_t;
typedef struct {
    tx_packet_t packets[TX_QUEUE_CAPACITY];
    uint8_t head, count, high_watermark;
    bool active, blocked, faulted, ready_during_attempt;
    uint64_t generation, attempts, accepted, accepted_bytes, resource_retries, fatal_errors, full_events;
} tx_queue_t;

typedef struct {
    const tx_queue_t *owner;
    const uint8_t *bytes;
    size_t length;
    uint64_t generation;
} tx_lease_t;

/* Fresh/quiescent storage only; serialize all calls in one transport owner. */
void tx_queue_init(tx_queue_t *queue);
/* Copies bytes. FULL leaves all pending packets unchanged. */
tx_result_t tx_queue_push(tx_queue_t *queue, const uint8_t *bytes, size_t length);
tx_result_t tx_queue_begin(tx_queue_t *queue, tx_lease_t *lease);
/* ACCEPTED means stack acceptance, not radio completion or file persistence. */
tx_result_t tx_queue_finish(tx_queue_t *queue, const tx_lease_t *lease, tx_outcome_t outcome);
tx_result_t tx_queue_on_ready(tx_queue_t *queue);

#endif
