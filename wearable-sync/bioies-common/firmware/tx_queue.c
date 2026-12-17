#include "tx_queue.h"
#include <string.h>

void tx_queue_init(tx_queue_t *queue)
{
    if (queue) memset(queue, 0, sizeof *queue);
}

tx_result_t tx_queue_push(tx_queue_t *queue, const uint8_t *bytes, size_t length)
{
    if (!queue || !bytes || length == 0 || length > BIOIES_MAX_PACKET_BYTES) return TX_INVALID;
    if (queue->faulted) return TX_FAULT;
    if (queue->count == TX_QUEUE_CAPACITY) { ++queue->full_events; return TX_FULL; }
    tx_packet_t *packet = &queue->packets[(queue->head + queue->count) % TX_QUEUE_CAPACITY];
    memmove(packet->bytes, bytes, length);
    packet->length = (uint16_t)length;
    ++queue->count;
    if (queue->count > queue->high_watermark) queue->high_watermark = queue->count;
    return TX_OK;
}

tx_result_t tx_queue_begin(tx_queue_t *queue, tx_lease_t *lease)
{
    if (!queue || !lease) return TX_INVALID;
    if (queue->faulted) return TX_FAULT;
    if (queue->active) return TX_BUSY;
    if (queue->blocked) return TX_BLOCKED;
    if (queue->count == 0) return TX_EMPTY;
    if (queue->generation == UINT64_MAX) return TX_INVALID;
    queue->active = true;
    queue->ready_during_attempt = false;
    ++queue->attempts;
    ++queue->generation;
    const tx_packet_t *packet = &queue->packets[queue->head];
    *lease = (tx_lease_t){queue, packet->bytes, packet->length, queue->generation};
    return TX_OK;
}

tx_result_t tx_queue_finish(tx_queue_t *queue, const tx_lease_t *lease, tx_outcome_t outcome)
{
    if (!queue) return TX_INVALID;
    if (!lease || lease->owner != queue || !queue->active ||
        lease->generation != queue->generation || lease->bytes != queue->packets[queue->head].bytes ||
        lease->length != queue->packets[queue->head].length) return TX_STALE;
    if (outcome != TX_ACCEPTED && outcome != TX_NO_RESOURCES && outcome != TX_FATAL) return TX_INVALID;
    queue->active = false;
    switch (outcome) {
    case TX_ACCEPTED:
        ++queue->accepted;
        queue->accepted_bytes += lease->length;
        queue->head = (queue->head + 1) % TX_QUEUE_CAPACITY;
        --queue->count;
        return TX_OK;
    case TX_NO_RESOURCES:
        ++queue->resource_retries;
        queue->blocked = !queue->ready_during_attempt;
        return queue->blocked ? TX_BLOCKED : TX_OK;
    case TX_FATAL:
        ++queue->fatal_errors;
        queue->faulted = true;
        return TX_FAULT;
    }
    return TX_INVALID;
}

tx_result_t tx_queue_on_ready(tx_queue_t *queue)
{
    if (!queue) return TX_INVALID;
    if (queue->faulted) return TX_FAULT;
    if (queue->active) queue->ready_during_attempt = true;
    queue->blocked = false;
    return TX_OK;
}
