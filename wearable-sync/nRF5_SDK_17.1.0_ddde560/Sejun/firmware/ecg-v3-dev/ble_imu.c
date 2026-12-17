#include "sdk_common.h"
#include "ble_imu.h"
#include "ble_srv_common.h"
#include "nrf_log.h"

#include <stdlib.h>

/**
 * @brief Function for handling the Connect event.
 * @param[in]   p_imu       IMU Service structure.
 * @param[in]   p_ble_evt   Event received from the BLE stack.
 */

static void on_write(ble_imu_t *p_imu, ble_evt_t const *p_ble_evt)
{
    ble_gatts_evt_write_t const *p_evt_write = &p_ble_evt->evt.gatts_evt.params.write;

    if ((p_evt_write->handle == p_imu->rx_handles.value_handle) && (p_imu->imu_write_handler != NULL))
    {
        p_imu->imu_write_handler(p_ble_evt->evt.gap_evt.conn_handle, p_imu,
                                           (uint8_t *)p_evt_write->data, p_evt_write->len);
    }
}

void ble_imu_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context)
{
    ble_imu_t *p_imu = (ble_imu_t *)p_context;

    switch (p_ble_evt->header.evt_id)
    {
    case BLE_GATTS_EVT_WRITE:
        on_write(p_imu, p_ble_evt);
        break;
    default:
        // No implementation needed.
        break;
    }
}

uint32_t ble_imu_init(ble_imu_t *p_imu, const ble_imu_init_t *p_imu_init)
{
    uint32_t err_code;
    ble_uuid_t ble_uuid;
    ble_add_char_params_t add_char_params;

    // Note: buffers are declared statically, no need for malloc. 
    p_imu->data_buffer_length = BLE_IMU_MAX_TX_RX_CHAR_LEN;
    // Initialize data_buffer_count to zero:
    p_imu->data_buffer_count = 0; 

    // Initialize the service structure.
    p_imu->imu_write_handler = p_imu_init->imu_write_handler;

    // Add service.
    ble_uuid128_t imu_base_uuid = {IMU_UUID_BASE};
    err_code = sd_ble_uuid_vs_add(&imu_base_uuid, &p_imu->uuid_type);
    VERIFY_SUCCESS(err_code);

    ble_uuid.type = p_imu->uuid_type;
    ble_uuid.uuid = IMU_UUID_SERVICE;

    err_code = sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &ble_uuid, &p_imu->service_handle);
    VERIFY_SUCCESS(err_code);

    // Templating based on ble_lbs.c
    // Add TX characteristic ~ Sends data to the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = IMU_UUID_CHAR_DATA;
    add_char_params.uuid_type = p_imu->uuid_type;
    add_char_params.init_len = sizeof(uint8_t);
    add_char_params.max_len = BLE_IMU_MAX_TX_RX_CHAR_LEN;
    add_char_params.is_var_len = true; 
    add_char_params.char_props.read = 1;
    add_char_params.char_props.notify = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.cccd_write_access = SEC_OPEN;

    err_code = characteristic_add(p_imu->service_handle, &add_char_params, &p_imu->tx_handles);

    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    // Add RX characteristic ~ Receives data from the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = IMU_UUID_CHAR_CONTROL;
    add_char_params.uuid_type = p_imu->uuid_type;
    add_char_params.init_len = sizeof(uint8_t);
    add_char_params.max_len = 2*sizeof(uint8_t);
    add_char_params.is_var_len = true;
    add_char_params.char_props.read = 1;
    add_char_params.char_props.write = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.write_access = SEC_OPEN;

    err_code = characteristic_add(p_imu->service_handle,
                                  &add_char_params, &p_imu->rx_handles);
    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    return err_code;
}

void ble_imu_send(uint16_t conn_handle, ble_imu_t *p_imu)
{
    uint32_t err_code;
    
    if (conn_handle != BLE_CONN_HANDLE_INVALID) {
      ble_gatts_hvx_params_t hvx_params;

      uint16_t hvx_len = p_imu->data_buffer_length;

      memset(&hvx_params, 0, sizeof(hvx_params));
      hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
      hvx_params.handle = p_imu->tx_handles.value_handle;
      hvx_params.p_data = p_imu->data_buffer;
      hvx_params.p_len = &hvx_len;
      // TODO: Only send if notifications are enabled?
      err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
      if (err_code != NRF_SUCCESS && err_code != 0x3401) {
        NRF_LOG_INFO("ble_imu_send Error Code: 0x%X", err_code); 
      }
    } else {
      err_code = NRF_ERROR_INVALID_STATE;
    }
}
