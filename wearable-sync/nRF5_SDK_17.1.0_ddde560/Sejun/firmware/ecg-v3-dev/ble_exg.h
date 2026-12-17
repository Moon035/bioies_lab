#ifndef BLE_EXG_H__
#define BLE_EXG_H__

#include <stdint.h>
#include <stdbool.h>
#include "ble.h"
#include "ble_srv_common.h"
#include "nrf_sdh_ble.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define BLE_EXG_BLE_OBSERVER_PRIO 2

    // Macro for defining a ble_exg instance.

#define BLE_EXG_DEF(_name)                          \
    static ble_exg_t _name;                         \
    NRF_SDH_BLE_OBSERVER(_name ## _obs,                    \
                         BLE_EXG_BLE_OBSERVER_PRIO, \
                         ble_exg_on_ble_evt, &_name)

// Create UUIDs:
#define EXG_UUID_BASE {0x57, 0x80, 0xD2, 0x94, 0xA3, 0xB2, 0xFE, 0x39, 0x5F, 0x87, 0xFD, 0x35, 0x00, 0x00, 0x8B, 0x22}

#define EXG_UUID_SERVICE 0xEEF0
#define EXG_UUID_CHAR_DATA 0xEEF1
#define EXG_UUID_CHAR_CONTROL 0xEEFF

#define BLE_EXG_MAX_TX_RX_CHAR_LEN 247 /**< Maximum length of the RX Characteristic (in bytes). */
#define BLE_EXG_PACKET_OFFSET 2 //[8-bit serial, 8-bit channel index]

// Forward declaration of the ble_exg_t type.
typedef struct ble_exg_s ble_exg_t;

typedef void (*ble_exg_write_handler_t)(uint16_t conn_handle, ble_exg_t *p_exg, uint8_t *data, uint16_t length);

/**
 * @brief ble_exg Service event type.
 */
typedef struct
{
    ble_exg_write_handler_t exg_write_handler; /**< Event handler to be called for handling received data. */
} ble_exg_init_t;

/**
 * @brief ble_exg Service structure.
 */
struct ble_exg_s
{
    uint16_t service_handle;                             /**< Handle of ble_exg Service (as provided by the BLE stack). */
    ble_gatts_char_handles_t rx_handles;                 /**< Handles related to the RX characteristic (as provided by the BLE stack). */
    ble_gatts_char_handles_t ch1_handles;                /**< Handles related to the TX characteristic (as provided by the BLE stack). */
    uint16_t conn_handle;                                /**< Handle of the current connection (as provided by the BLE stack, is BLE_CONN_HANDLE_INVALID if not in a connection). */
    uint8_t uuid_type;                                   /**< UUID type for the ble_exg Service. */
    uint8_t exg_ch1_buffer[BLE_EXG_MAX_TX_RX_CHAR_LEN];  /**< Buffer for sending data to the peer device. */
    uint8_t exg_ch2_buffer[BLE_EXG_MAX_TX_RX_CHAR_LEN];
    uint16_t data_buffer_count;                          /**< Counter for data buffer. */
    uint16_t data_buffer_length;                         /**< Length of the data buffer. */
    ble_exg_write_handler_t exg_write_handler; /**< Event handler to be called for handling received data. */
};

// Function for initializing the ble_exg service.
uint32_t ble_exg_init(ble_exg_t *p_exg, const ble_exg_init_t *p_exg_init);

// Function for handling the Application's BLE Stack events.
void ble_exg_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context);

// Function for sending a string to the peer.
void ble_exg_send(bool ch1_send, bool ch2_send, uint16_t conn_handle, ble_exg_t *p_exg);

#ifdef __cplusplus
}
#endif

#endif // BLE_EXG_H__
