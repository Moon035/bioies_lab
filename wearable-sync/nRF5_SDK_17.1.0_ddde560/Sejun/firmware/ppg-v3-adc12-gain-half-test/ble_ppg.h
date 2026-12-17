#ifndef BLE_PPG_H__
#define BLE_PPG_H__

#include <stdint.h>
#include <stdbool.h>
#include "ble.h"
#include "ble_srv_common.h"
#include "nrf_sdh_ble.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define BLE_PPG_BLE_OBSERVER_PRIO 2

    // Macro for defining a ble_ppg instance.

#define BLE_PPG_DEF(_name)                          \
    static ble_ppg_t _name;                         \
    NRF_SDH_BLE_OBSERVER(_name ## _obs,                    \
                         BLE_PPG_BLE_OBSERVER_PRIO, \
                         ble_ppg_on_ble_evt, &_name)

// Create UUIDs:
#define PPG_UUID_BASE {0x57, 0x80, 0xD2, 0x94, 0xA3, 0xB2, 0xFE, 0x39, 0x5F, 0x87, 0xFD, 0x35, 0x00, 0x00, 0x8B, 0x22}

#define PPG_UUID_SERVICE 0x40A0
#define PPG_UUID_CHAR_DATA 0x40A1
#define PPG_UUID_CHAR_CONTROL 0x40AF

// PPG Control Command Flags
#define PPG_CMD_UPDATE_REGISTERS 0xB0

#define BLE_PPG_MAX_TX_RX_CHAR_LEN 247 /**< Maximum length of the RX Characteristic (in bytes). */
// TODO[PPG]: Subject to change! We may want a longer timestamp?
#define BLE_PPG_PACKET_OFFSET 2 //[8-bit serial, 8-bit ch counter]

// Forward declaration of the ble_ppg_t type.
typedef struct ble_ppg_s ble_ppg_t;

typedef void (*ble_ppg_write_handler_t)(uint16_t conn_handle, ble_ppg_t *p_ppg, uint8_t *data, uint16_t length);

/**
 * @brief ble_ppg Service event type.
 */
typedef struct
{
    ble_ppg_write_handler_t ppg_write_handler; /**< Event handler to be called for handling received data. */
} ble_ppg_init_t;

/**
 * @brief ble_ppg Service structure.
 */
struct ble_ppg_s
{
    uint16_t service_handle;                             /**< Handle of ble_ppg Service (as provided by the BLE stack). */
    ble_gatts_char_handles_t receiver_handles;           /**< Handles related to the RX characteristic (). */
    ble_gatts_char_handles_t sender_handles;                /**< Handles related to the TX characteristic (). */
    uint16_t conn_handle;                                /**< Handle of the current connection (as provided by the BLE stack, is BLE_CONN_HANDLE_INVALID if not in a connection). */
    uint8_t uuid_type;                                   /**< UUID type for the ble_ppg Service. */
    uint8_t ch1_buffer[BLE_PPG_MAX_TX_RX_CHAR_LEN];  /**< Buffer for sending data to the peer device. */
    uint8_t ch2_buffer[BLE_PPG_MAX_TX_RX_CHAR_LEN];
    uint16_t data_buffer_count;                          /**< Counter for data buffer. */
    uint16_t data_buffer_length;                         /**< Length of the data buffer. */
    ble_ppg_write_handler_t ppg_write_handler; /**< Event handler to be called for handling received data. */
};

// Function for initializing the ble_ppg service.
uint32_t ble_ppg_init(ble_ppg_t *p_ppg, const ble_ppg_init_t *p_ppg_init);

// Function for handling the Application's BLE Stack events.
void ble_ppg_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context);

// Function for sending a string to the peer.
// RETURNS # of bytes sent
uint32_t ble_ppg_send(uint16_t conn_handle, ble_ppg_t *p_ppg, uint8_t active_chs);

#ifdef __cplusplus
}
#endif

#endif // BLE_PPG_H__
