#ifndef BLE_CTRL_H__
#define BLE_CTRL_H__

#include <stdint.h>
#include <stdbool.h>
#include "ble.h"
#include "ble_srv_common.h"
#include "nrf_sdh_ble.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define BLE_CTRL_BLE_OBSERVER_PRIO 2

    // Macro for defining a ble_ctrl instance.

#define BLE_CTRL_DEF(_name)                          \
    static ble_ctrl_t _name;                         \
    NRF_SDH_BLE_OBSERVER(_name ## _obs,                    \
                         BLE_CTRL_BLE_OBSERVER_PRIO, \
                         ble_ctrl_on_ble_evt, &_name)

// Create UUIDs:
#define CTRL_UUID_BASE {0x57, 0x80, 0xD2, 0x94, 0xA3, 0xB2, 0xFE, 0x39, 0x5F, 0x87, 0xFD, 0x35, 0x00, 0x00, 0x8B, 0x22}

#define CTRL_UUID_SERVICE               0xC000
#define CTRL_UUID_CHAR_CONTROL          0xC001
#define CTRL_UUID_CHAR_STATUS           0xC002

// Control command values:
#define CTRL_CMD_BLE_MODE1          0xB1 // Mode 1 = EMG only
#define CTRL_CMD_BLE_MODE2          0xB2 // Mode 2 = EMG + IMU
#define CTRL_CMD_BLE_MODE3          0xB3 // Mode 3 = IMU only < Requires EMG timer!
#define CTRL_CMD_BLE_PERIPHERAL_ACK 0xCF
#define CTRL_CMD_BLE_GET_INFO       0xBE
#define CTRL_CMD_BLE_PAUSE          0xBF

// Synchronization commands:
#define CTRL_CMD_RTT_REQUEST        0xE1

// Synchronization response flags:
#define CTRL_STAT_RTT_REQUEST_ACK   0xE0


// Mode 1, 3 mods (ADS1291/2)
// second byte: CONFIG1
// third byte: Ch1SET
// 4th byte: Ch2set

// Control status values [byte 0]
#define CTRL_STAT_NORMAL_OPERATION 0x00
#define CTRL_STAT_INFO_STRING      0x01
#define CTRL_STAT_INFO_BYTES_SENT  0x02
#define CTRL_STAT_INFO_PERIPHERALS 0x03
#define CTRL_STAT_ERROR            0x05
#define CTRL_STAT_ERASE_UPDATE     0xE1
#define CTRL_STAT_WRITE_UPDATE     0xA0

// Control error types [byte 1]
#define CTRL_STAT_ERROR_NONE                      0x00
#define CTRL_STAT_ERROR_DEVICE_NOT_INITIALIZED    0x01  // Cause unknown. 
#define CTRL_STAT_ERROR_DEVICE_MISSING_TIMESTAMP  0x02
#define CTRL_STAT_ERROR_DEVICE_NAND_NOT_FOUND     0x03

#define BLE_CTRL_MAX_TX_RX_CHAR_LEN 246 /**< Maximum length of the RX Characteristic (in bytes). */
// TODO: Delete this!
#define NAND_FLASH_PAGE_SIZE_PACKETS (1 + 4224/BLE_CTRL_MAX_TX_RX_CHAR_LEN) // Round up

// Forward declaration of the ble_ctrl_t type.
typedef struct ble_ctrl_s ble_ctrl_t;

typedef void (*ble_ctrl_write_handler_t)(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint8_t *data, uint16_t length);

/**
 * @brief ble_ctrl Service event type.
 */
typedef struct
{
    ble_ctrl_write_handler_t ctrl_write_handler; /**< Event handler to be called for handling received data. */
} ble_ctrl_init_t;

/**
 * @brief ble_ctrl Service structure.
 */
struct ble_ctrl_s
{
    uint16_t service_handle;                             /**< Handle of ble_ctrl Service (as provided by the BLE stack). */
    ble_gatts_char_handles_t rx_handles;                 /**< Handles related to the RX characteristic (as provided by the BLE stack). */
    ble_gatts_char_handles_t tx_handles;                 /**< Handles related to the TX characteristic (as provided by the BLE stack). */
    uint16_t conn_handle;                                /**< Handle of the current connection (as provided by the BLE stack, is BLE_CONN_HANDLE_INVALID if not in a connection). */
    uint8_t uuid_type;                                   /**< UUID type for the ble_ctrl Service. */
    uint8_t ctrl_status_buffer[BLE_CTRL_MAX_TX_RX_CHAR_LEN];  /**< Buffer for storing data received from the peer. */
    uint8_t ctrl_cmd_buffer[BLE_CTRL_MAX_TX_RX_CHAR_LEN];
    uint16_t data_buffer_count;                          /**< Length of the data buffer. */
    uint16_t data_buffer_length;                         /**< Length of the data buffer. */
    uint32_t bytes_sent;
    uint32_t ads_samples_count;
    ble_ctrl_write_handler_t ctrl_write_handler; /**< Event handler to be called for handling received data. */
};

// Function for initializing the ble_ctrl service.
uint32_t ble_ctrl_init(ble_ctrl_t *p_ctrl, const ble_ctrl_init_t *p_ctrl_init);

// Function for handling the Application's BLE Stack events.
void ble_ctrl_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context);

// Function for sending a string to the peer.
void ble_ctrl_send_status(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint16_t length);

void ble_update_packet_loss_counter(uint16_t conn_handle, ble_ctrl_t *p_ctrl);

void ble_ctrl_send_readback(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint8_t *buffer, uint16_t length); 

#ifdef __cplusplus
}
#endif

#endif // BLE_CTRL_H__
