#ifndef BLE_IMU_H__
#define BLE_IMU_H__

#include <stdint.h>
#include <stdbool.h>
#include "ble.h"
#include "ble_srv_common.h"
#include "nrf_sdh_ble.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define BLE_IMU_BLE_OBSERVER_PRIO 2

    // Macro for defining a ble_imu instance.

#define BLE_IMU_DEF(_name)                          \
    static ble_imu_t _name;                         \
    NRF_SDH_BLE_OBSERVER(_name ## _obs,                    \
                         BLE_IMU_BLE_OBSERVER_PRIO, \
                         ble_imu_on_ble_evt, &_name)

// Create UUIDs: 
#define IMU_UUID_BASE {0x57, 0x80, 0xD2, 0x94, 0xA3, 0xB2, 0xFE, 0x39, 0x5F, 0x87, 0xFD, 0x35, 0x00, 0x00, 0x8B, 0x22}

#define IMU_UUID_SERVICE 0xA3A0
#define IMU_UUID_CHAR_DATA 0xA3A5
#define IMU_UUID_CHAR_CONTROL 0xA3AF

// Command values
#define IMU_CMD_SAMPLING_RATE_DIVIDER 0x5F

#define BLE_IMU_MAX_TX_RX_CHAR_LEN 241 /**< Maximum length of the RX Characteristic (in bytes). */

// Forward declaration of the ble_imu_t type.
typedef struct ble_imu_s ble_imu_t;

typedef void (*ble_imu_write_handler_t)(uint16_t conn_handle, ble_imu_t *p_imu, uint8_t *data, uint16_t length);

/**
 * @brief ble_imu Service event type.
 */
typedef struct
{
    ble_imu_write_handler_t imu_write_handler; /**< Event handler to be called for handling received data. */
} ble_imu_init_t;

/**
 * @brief ble_imu Service structure.
 */
struct ble_imu_s
{
    uint16_t service_handle;                             /**< Handle of ble_imu Service (as provided by the BLE stack). */
    ble_gatts_char_handles_t rx_handles;                 /**< Handles related to the RX characteristic (as provided by the BLE stack). */
    ble_gatts_char_handles_t tx_handles;                 /**< Handles related to the TX characteristic (as provided by the BLE stack). */
    uint16_t conn_handle;                                /**< Handle of the current connection (as provided by the BLE stack, is BLE_CONN_HANDLE_INVALID if not in a connection). */
    uint8_t uuid_type;                                   /**< UUID type for the ble_imu Service. */
    uint8_t data_buffer[BLE_IMU_MAX_TX_RX_CHAR_LEN];     /**< Buffer for storing data received from the peer. */
    uint16_t data_buffer_count;                          /**< Length of the data buffer. */
    uint16_t data_buffer_length;                         /**< Length of the data buffer. */
    uint16_t sampling_divider;                           /**< Sampling rate divider for IMU (based on ADS129x drdy triggers)*/
    ble_imu_write_handler_t imu_write_handler; /**< Event handler to be called for handling received data. */
};

// Function for initializing the ble_imu service.
uint32_t ble_imu_init(ble_imu_t *p_imu, const ble_imu_init_t *p_imu_init);

// Function for handling the Application's BLE Stack events.
void ble_imu_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context);

// Function for sending a string to the peer.
void ble_imu_send(uint16_t conn_handle, ble_imu_t *p_imu);

#ifdef __cplusplus
}
#endif

#endif // BLE_IMU_H__
