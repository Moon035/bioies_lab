#ifndef TEST_BLE_H
#define TEST_BLE_H
#include <stdint.h>
#include <stdbool.h>
#define BLE_CONN_HANDLE_INVALID 65535
#define NRF_SUCCESS 0
#define NRF_ERROR_RESOURCES 19
#define BLE_GATTS_SRVC_TYPE_PRIMARY 1
#define BLE_GATT_HVX_NOTIFICATION 1
#define BLE_GATTS_OP_WRITE_REQ 1
#define BLE_GATTS_AUTHORIZE_TYPE_READ 1
#define BLE_GATT_STATUS_SUCCESS 0
#define BLE_GATT_STATUS_ATTERR_INVALID_OFFSET 7
enum { BLE_GAP_EVT_CONNECTED=1, BLE_GAP_EVT_DISCONNECTED, BLE_GATTS_EVT_HVN_TX_COMPLETE, BLE_GATTS_EVT_WRITE, BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST };
typedef struct { uint16_t uuid; uint8_t type; } ble_uuid_t;
typedef struct { uint16_t value_handle, cccd_handle; } ble_gatts_char_handles_t;
typedef struct { uint16_t handle, offset, len; uint8_t op; uint8_t data[24]; } ble_gatts_evt_write_t;
typedef struct { uint16_t handle, offset; } ble_gatts_evt_read_t;
typedef struct { uint8_t type; union { ble_gatts_evt_read_t read; } request; } ble_gatts_evt_rw_authorize_request_t;
typedef struct { uint16_t gatt_status; uint8_t update; uint16_t offset, len; const uint8_t *p_data; } ble_gatts_authorize_params_t;
typedef struct { uint8_t type; union { ble_gatts_authorize_params_t read; } params; } ble_gatts_rw_authorize_reply_params_t;
typedef struct {
    struct { uint16_t evt_id; } header;
    union {
        struct { uint16_t conn_handle; } gap_evt;
        struct { uint16_t conn_handle; struct { ble_gatts_evt_write_t write; ble_gatts_evt_rw_authorize_request_t authorize_request; } params; } gatts_evt;
    } evt;
} ble_evt_t;
typedef struct { uint16_t len, offset; uint8_t *p_value; } ble_gatts_value_t;
typedef struct { uint16_t handle; uint8_t type; const uint8_t *p_data; uint16_t *p_len; } ble_gatts_hvx_params_t;
uint32_t sd_ble_gatts_service_add(uint8_t type, const ble_uuid_t *uuid, uint16_t *handle);
uint32_t sd_ble_gatts_value_set(uint16_t connection, uint16_t handle, const ble_gatts_value_t *value);
uint32_t sd_ble_gatts_hvx(uint16_t connection, const ble_gatts_hvx_params_t *params);
uint32_t sd_ble_gatts_rw_authorize_reply(uint16_t connection, const ble_gatts_rw_authorize_reply_params_t *params);
#endif
