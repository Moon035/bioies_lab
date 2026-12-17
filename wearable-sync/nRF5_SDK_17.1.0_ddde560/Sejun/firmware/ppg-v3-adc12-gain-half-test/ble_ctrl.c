#include "sdk_common.h"
#include "ble_ctrl.h"
#include "ble_srv_common.h"

#include <stdlib.h>

/**
 * @brief Function for handling the Connect event.
 * @param[in]   p_ctrl       CTRL Service structure.
 * @param[in]   p_ble_evt   Event received from the BLE stack.
 */

static volatile bool ble_xfer_complete = true;
static volatile uint8_t ble_xfer_count = 0;

static void on_write(ble_ctrl_t *p_ctrl, ble_evt_t const *p_ble_evt)
{
    ble_gatts_evt_write_t const *p_evt_write = &p_ble_evt->evt.gatts_evt.params.write;

    if ((p_evt_write->handle == p_ctrl->rx_handles.value_handle) && (p_ctrl->ctrl_write_handler != NULL))
    {
        p_ctrl->ctrl_write_handler(p_ble_evt->evt.gap_evt.conn_handle, p_ctrl,
                                           (uint8_t *)p_evt_write->data, p_evt_write->len);
    }
}

void ble_ctrl_on_ble_evt(ble_evt_t const *p_ble_evt, void *p_context)
{
    ble_ctrl_t *p_ctrl = (ble_ctrl_t *)p_context;

    switch (p_ble_evt->header.evt_id)
    {
    case BLE_GATTS_EVT_WRITE:
        on_write(p_ctrl, p_ble_evt);
        break;
    case BLE_GATTS_EVT_HVN_TX_COMPLETE:
        ble_xfer_count--;
        if (ble_xfer_count < NAND_FLASH_PAGE_SIZE_PACKETS) {
            ble_xfer_complete = true;
        }
        // TODO: Handle BLE_GATTS_EVT_HVN_TX_COMPLETE for readback mode <will need a static volatile flag> 
        break;
    case BLE_GATTS_EVT_TIMEOUT:
        // TODO: Handle BLE_GATTS_EVT_TIMEOUT
        break; 
    default:
        // No implementation needed.
        break;
    }
}

uint32_t ble_ctrl_init(ble_ctrl_t *p_ctrl, const ble_ctrl_init_t *p_ctrl_init)
{
    uint32_t err_code;
    ble_uuid_t ble_uuid;
    ble_add_char_params_t add_char_params;

    // Note: buffers are declared statically, no need for malloc. 
    p_ctrl->data_buffer_length = BLE_CTRL_MAX_TX_RX_CHAR_LEN;
    // Initialize data_buffer_count to zero:
    p_ctrl->data_buffer_count = 0;

    // Initialize the service structure.
    p_ctrl->ctrl_write_handler = p_ctrl_init->ctrl_write_handler;

    // Add service.
    ble_uuid128_t ctrl_base_uuid = {CTRL_UUID_BASE};
    err_code = sd_ble_uuid_vs_add(&ctrl_base_uuid, &p_ctrl->uuid_type);
    VERIFY_SUCCESS(err_code);

    ble_uuid.type = p_ctrl->uuid_type;
    ble_uuid.uuid = CTRL_UUID_SERVICE;

    err_code = sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &ble_uuid, &p_ctrl->service_handle);
    VERIFY_SUCCESS(err_code);

    // Templating based on ble_lbs.c
    // Add TX characteristic ~ Sends data to the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = CTRL_UUID_CHAR_STATUS;
    add_char_params.uuid_type = p_ctrl->uuid_type;
    add_char_params.init_len = sizeof(uint8_t);
    add_char_params.max_len = BLE_CTRL_MAX_TX_RX_CHAR_LEN;
    add_char_params.is_var_len = true; 
    add_char_params.char_props.read = 1;
    add_char_params.char_props.notify = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.cccd_write_access = SEC_OPEN;

    err_code = characteristic_add(p_ctrl->service_handle, &add_char_params, &p_ctrl->tx_handles);

    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    // Add RX characteristic ~ Receives data from the client.
    memset(&add_char_params, 0, sizeof(add_char_params));
    add_char_params.uuid = CTRL_UUID_CHAR_CONTROL;
    add_char_params.uuid_type = p_ctrl->uuid_type;
    add_char_params.init_len = sizeof(uint8_t);
    add_char_params.max_len = BLE_CTRL_MAX_TX_RX_CHAR_LEN;
    add_char_params.is_var_len = true;
    add_char_params.char_props.read = 1;
    add_char_params.char_props.write = 1;

    add_char_params.read_access = SEC_OPEN;
    add_char_params.write_access = SEC_OPEN;
    // cccd_write_access is for sending notifications to the client.
    add_char_params.cccd_write_access = SEC_OPEN;

    err_code = characteristic_add(p_ctrl->service_handle, &add_char_params, &p_ctrl->rx_handles);
    if (err_code != NRF_SUCCESS)
    {
        return err_code;
    }

    return err_code;
}

void ble_update_packet_loss_counter(uint16_t conn_handle, ble_ctrl_t *p_ctrl) {
    uint32_t err_code;
    if (conn_handle != BLE_CONN_HANDLE_INVALID) {
      ble_gatts_hvx_params_t hvx_params;
      
      uint16_t hvx_len = 1 + sizeof(p_ctrl->bytes_sent) + sizeof(p_ctrl->ads_samples_count);
      p_ctrl->bytes_sent += hvx_len;

      uint8_t data[9];
      data[0] = CTRL_STAT_INFO_BYTES_SENT;
      memcpy(&data[1], &p_ctrl->bytes_sent, sizeof(p_ctrl->bytes_sent));
      memcpy(&data[5], &p_ctrl->ads_samples_count, sizeof(p_ctrl->ads_samples_count));

      memset(&hvx_params, 0, sizeof(hvx_params));
      hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
      hvx_params.handle = p_ctrl->tx_handles.value_handle;
      hvx_params.p_data = (const uint8_t*)data;
      hvx_params.p_len = &hvx_len;

      err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
    }
}

void ble_ctrl_send_status(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint16_t length) {
    uint32_t err_code;

    if (conn_handle != BLE_CONN_HANDLE_INVALID) {
      ble_gatts_hvx_params_t hvx_params;

      uint16_t hvx_len = length;

      memset(&hvx_params, 0, sizeof(hvx_params));
      hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
      hvx_params.handle = p_ctrl->tx_handles.value_handle;
      hvx_params.p_data = p_ctrl->ctrl_status_buffer;
      hvx_params.p_len = &hvx_len;
      
      p_ctrl->bytes_sent += hvx_len;
      err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
    }
}

void ble_ctrl_send_readback(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint8_t *buffer, uint16_t length) {
    ble_xfer_count++;
    if (ble_xfer_count == NAND_FLASH_PAGE_SIZE_PACKETS) {
        ble_xfer_complete = false;
    }

    uint32_t err_code;

    if (conn_handle != BLE_CONN_HANDLE_INVALID) {
      ble_gatts_hvx_params_t hvx_params;

      uint16_t hvx_len = length;

      memset(&hvx_params, 0, sizeof(hvx_params));
      hvx_params.type = BLE_GATT_HVX_NOTIFICATION;
      hvx_params.handle = p_ctrl->tx_handles.value_handle;
      hvx_params.p_data = buffer;
      hvx_params.p_len = &hvx_len;
      
      p_ctrl->bytes_sent += hvx_len;
      err_code = sd_ble_gatts_hvx(conn_handle, &hvx_params);
    } else {
      err_code = NRF_ERROR_INVALID_STATE;
    }
    while (!ble_xfer_complete) {
       __WFE();
    }
}