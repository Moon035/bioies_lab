#ifndef BIOIES_BLE_V3_H
#define BIOIES_BLE_V3_H
#include "ble.h"
#include "../tx_queue.h"
enum {
    BIOIES_V3_START = 1, BIOIES_V3_STOP = 2,
    BIOIES_V3_RUNNING = 2, BIOIES_V3_DRAINING = 3,
    BIOIES_V3_TRANSPORT_FAULT = 4, BIOIES_V3_INCOMPLETE = 5, BIOIES_V3_COMPLETE = 6
};
uint32_t ble_v3_init(uint8_t uuid_type);
void ble_v3_clock_source(bool (*read_tick)(uint64_t *));
void ble_v3_event(ble_evt_t const *event);
void ble_v3_mtu(uint16_t connection, uint16_t mtu);
/* Configure before connecting; budget bounds stack calls per main pass. */
bool ble_v3_stream_config(uint16_t packet_bytes, uint8_t send_budget);
uint8_t ble_v3_command(void);
bool ble_v3_ready(void);
bool ble_v3_faulted(void);
bool ble_v3_restart_requested(void);
/* First transport failure. Stored in status byte 5. */
enum {
    BIOIES_LINK_OK, BIOIES_LINK_DISCONNECTED, BIOIES_LINK_UNSUBSCRIBED,
    BIOIES_LINK_SEND_FAILED, BIOIES_LINK_CLOCK_REPLY_FAILED,
    BIOIES_LINK_STATUS_FAILED, BIOIES_LINK_AUDIT_FAILED,
    BIOIES_LINK_DIAGNOSTICS_FAILED, BIOIES_LINK_SESSION_FAILED
};
void ble_v3_status(uint8_t status);
void ble_v3_diagnostics(uint8_t sensor, uint8_t fault, uint8_t queue_high, uint16_t rate_hz);
void ble_v3_pump(tx_queue_t *queue);
void ble_v3_audit(uint32_t stream, uint64_t samples, uint64_t packets, bool faulted);
#endif
