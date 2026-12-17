// ble_ppg.c
#include "sdk_common.h"
#include "ble_ppg.h"
#include "ble_srv_common.h"
#include "nrf_log.h"

#include <stdlib.h>

/**
 * @brief Function for handling the Connect event.
 * @param[in]   p_ppg       PPG Service structure.
 * @param[in]   p_ble_evt   Event received from the BLE stack.
 */

static void on_write(ble_ppg_t *p_ppg, ble_evt_t const *p_ble_evt)
{
    ble_gatts_evt_write_t const *p_evt_write = &p_ble_evt->evt.gatts_evt.params.write;

    if ((p_evt_write->handle == p_ppg->receiver_handles.value_handle) && (p_ppg->ppg_write_handler != NULL))
    {
        p_ppg->ppg_write_handler(p_ble_evt->evt.gap_evt.conn_handle, p_ppg,
                                           (uint8_t *)p_evt_write->data, p_evt_write->len);
    }
}

void ble_ppg_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context)
{
    ble_ppg_t *p_ppg = (ble_ppg_t *)p_context;

    switch (p_ble_evt->header.evt_id)
    {
    case BLE_GATTS_EVT_WRITE:
        on_write(p_ppg, p_ble_evt);
        break;
    default:
        // No implementation needed.
        break;
    }
}

uint32_t ble_ppg_init(ble_ppg_t *p_ppg, const ble_ppg_init_t *p_ppg_init)
{
    uint32_t err_code;
    ble_uuid_t ble_uuid;
    ble_add_char_params_t add_char_params;

    p_ppg->data_buffer_length = BLE_PPG_MAX_TX_RX_CHAR_LEN;
    // Initialize data_buffer_count to zero:
    p_ppg->data_buffer_count = 0;

    // Initialize the service structure.
    p_ppg->ppg_write_handler = p_ppg_init->ppg_write_handler;

    // Add service.
    ble_uuid128_t ppg_base_uuid = {PPG_UUID_BASE};
    err_code = sd_ble_uuid_vs_add(&ppg_base_uuid, &p_ppg->uuid_type);
    VERIFY_SUCCESS(err_code);

    ble_uuid.type = p_ppg->uuid_type;
    ble_uuid.uuid = PPG_UUID_SERVICE;

    err_code = sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &ble_uuid, &p_ppg->service_handle);
    VERIFY_SUCCESS(err_code);

    // Templating based on ble_lbs.c
    // Add Ch01 characteristic ~ Sends data to the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = PPG_UUID_CHAR_DATA;
    add_char_params.uuid_type = p_ppg->uuid_type;
    add_char_params.init_len = BLE_PPG_MAX_TX_RX_CHAR_LEN;
    add_char_params.max_len = BLE_PPG_MAX_TX_RX_CHAR_LEN;
    add_char_params.is_var_len = true;
    add_char_params.char_props.read = 1;
    add_char_params.char_props.notify = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.cccd_write_access = SEC_OPEN;

    err_code = characteristic_add(p_ppg->service_handle, &add_char_params, &p_ppg->sender_handles);

    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    // Add RX characteristic ~ Receives data from the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = PPG_UUID_CHAR_CONTROL;
    add_char_params.uuid_type = p_ppg->uuid_type;
    add_char_params.init_len = sizeof(uint8_t);
    add_char_params.max_len = 27 * sizeof(uint8_t);
    add_char_params.is_var_len = true;
    add_char_params.char_props.read = 1;
    add_char_params.char_props.write = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.write_access = SEC_OPEN;
    
    err_code = characteristic_add(p_ppg->service_handle,
                                  &add_char_params, &p_ppg->receiver_handles);
    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    return err_code;
}

// Replace active channel with "selected channel", either 0x01 or 0x02
uint32_t ble_ppg_send(uint16_t conn_handle, ble_ppg_t *p_ppg, uint8_t active_chs) {
    uint32_t bytes_sent = 0;
    uint32_t err_code = NRF_SUCCESS;
    
    if (conn_handle != BLE_CONN_HANDLE_INVALID) {
        ble_gatts_hvx_params_t hvx_params;

        uint16_t hvx_len = p_ppg->data_buffer_length;
        if ((active_chs & 0x80) == 0x80) { // Channel 1
            memset(&hvx_params, 0, sizeof(hvx_params));
            hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
            hvx_params.handle = p_ppg->sender_handles.value_handle;
            hvx_params.p_data = p_ppg->ch1_buffer;
            hvx_params.p_len = &hvx_len;
        
            err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
            bytes_sent += hvx_len;
        }
        if ((active_chs & 0x40) == 0x40) { // Channel 2
            memset(&hvx_params, 0, sizeof(hvx_params));
            hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
            hvx_params.handle = p_ppg->sender_handles.value_handle;
            hvx_params.p_data = p_ppg->ch2_buffer;
            hvx_params.p_len = &hvx_len;
        
            err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
            bytes_sent += hvx_len;
        }
        
        if (err_code != NRF_SUCCESS && err_code != 0x3401) {
            NRF_LOG_INFO("ble_ppg_send Error Code: 0x%X", err_code); 
        }
    } else {
        err_code = NRF_ERROR_INVALID_STATE;
    }
    return bytes_sent;
}
