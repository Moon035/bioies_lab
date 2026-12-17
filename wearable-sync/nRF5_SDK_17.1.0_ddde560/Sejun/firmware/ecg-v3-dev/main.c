/**
 * Copyright (c) 2014 - 2021, Nordic Semiconductor ASA
 *
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form, except as embedded into a Nordic
 *    Semiconductor ASA integrated circuit in a product or a software update for
 *    such product, must reproduce the above copyright notice, this list of
 *    conditions and the following disclaimer in the documentation and/or other
 *    materials provided with the distribution.
 *
 * 3. Neither the name of Nordic Semiconductor ASA nor the names of its
 *    contributors may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * 4. This software, with or without modification, must only be used with a
 *    Nordic Semiconductor ASA integrated circuit.
 *
 * 5. Any software provided in binary form under this license must not be reverse
 *    engineered, decompiled, modified and/or disassembled.
 *
 * THIS SOFTWARE IS PROVIDED BY NORDIC SEMICONDUCTOR ASA "AS IS" AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY, NONINFRINGEMENT, AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL NORDIC SEMICONDUCTOR ASA OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 * GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */
/** @file
 *
 * @defgroup ble_sdk_app_exg_main main.c
 * @{
 * @ingroup ble_sdk_app_exg
 * @brief Template project main file.
 *
 * This file contains a exg for creating a new application. It has the code necessary to wakeup
 * from button, advertise, get a connection restart advertising on disconnect and if no new
 * connection created go back to system-off mode.
 * It can easily be used as a starting point for creating a new application, the comments identified
 * with 'YOUR_JOB' indicates where and how you can customize.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "nordic_common.h"
#include "nrf.h"
#include "app_error.h"
#include "ble.h"
#include "ble_hci.h"
#include "ble_srv_common.h"
#include "ble_advdata.h"
#include "ble_advertising.h"
#include "ble_conn_params.h"
#include "nrf_sdh.h"
#include "nrf_sdh_soc.h"
#include "nrf_sdh_ble.h"
#include "app_timer.h"
#include "fds.h"
#include "peer_manager.h"
#include "peer_manager_handler.h"
#include "sensorsim.h"
#include "ble_conn_state.h"
#include "nrf_ble_gatt.h"
#include "nrf_ble_qwr.h"
#include "nrf_pwr_mgmt.h"
#include "nrf_drv_gpiote.h"
#include "nrf_nvic.h"
#include "nrf_drv_timer.h"
#include "device_clock_nrf.h"
#include "ble_v3.h"
#include "../../../../bioies-common/firmware/ecg_session.h"
#include "nrf_delay.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

// Board definitions:
#include "custom_board.h"

// For custom BLE service:
#include "ble_exg.h"
#if IMU_ENABLED
#include "ble_imu.h"
#endif
#include "ble_ctrl.h"

// Peripheral drivers:
#include "ads1292.h"
#include "../../../../bioies-common/firmware/acquisition_config.h"

#if ADS1292_SAMPLING_RATE != BIOIES_ECG_RATE_HZ
#error "ADC and ECG acquisition rates must match"
#endif
#if IMU_ENABLED
#include "icm20948.h"
#endif

static volatile enum recording_mode_t recording_mode = RECORDING_MODE_DISABLED;

static bool ble_connected = false;
static bool peripheral_info_sent = false;

#if ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_SHORT
#define DEVICE_NAME "m17_ECG_SHORT"
#elif ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_TEST
#define DEVICE_NAME "m17_ECG_1HZ"
#else
#define DEVICE_NAME "m17_ads1292"
#endif
#define MANUFACTURER_NAME "JIIM"               /**< Manufacturer. Will be passed to Device Information Service. */
#define APP_ADV_INTERVAL 300                    /**< The advertising interval (in units of 0.625 ms. This value corresponds to 187.5 ms). */

#define APP_ADV_DURATION 18000  /**< The advertising duration (180 seconds) in units of 10 milliseconds. */
#define APP_BLE_OBSERVER_PRIO 3 /**< Application's BLE observer priority. You shouldn't need to modify this value. */
#define APP_BLE_CONN_CFG_TAG 1  /**< A tag identifying the SoftDevice BLE configuration. */

#define MIN_CONN_INTERVAL MSEC_TO_UNITS(7.5, UNIT_1_25_MS) /**< Minimum acceptable connection interval (0.1 seconds). */
#define MAX_CONN_INTERVAL MSEC_TO_UNITS(7.5, UNIT_1_25_MS) /**< Maximum acceptable connection interval (0.2 second). */
#define SLAVE_LATENCY 0                                    /**< Slave latency. */
#define CONN_SUP_TIMEOUT MSEC_TO_UNITS(4000, UNIT_10_MS)   /**< Connection supervisory timeout (4 seconds). */

#define FIRST_CONN_PARAMS_UPDATE_DELAY APP_TIMER_TICKS(5000) /**< Time from initiating event (connect or start of notification) to first time sd_ble_gap_conn_param_update is called (5 seconds). */
#define NEXT_CONN_PARAMS_UPDATE_DELAY APP_TIMER_TICKS(30000) /**< Time between each call to sd_ble_gap_conn_param_update after the first call (30 seconds). */
#define MAX_CONN_PARAMS_UPDATE_COUNT 3                       /**< Number of attempts before giving up the connection parameter negotiation. */

#define SEC_PARAM_BOND 1                               /**< Perform bonding. */
#define SEC_PARAM_MITM 0                               /**< Man In The Middle protection not required. */
#define SEC_PARAM_LESC 0                               /**< LE Secure Connections not enabled. */
#define SEC_PARAM_KEYPRESS 0                           /**< Keypress notifications not enabled. */
#define SEC_PARAM_IO_CAPABILITIES BLE_GAP_IO_CAPS_NONE /**< No I/O capabilities. */
#define SEC_PARAM_OOB 0                                /**< Out Of Band data not available. */
#define SEC_PARAM_MIN_KEY_SIZE 7                       /**< Minimum encryption key size. */
#define SEC_PARAM_MAX_KEY_SIZE 16                      /**< Maximum encryption key size. */

#define DEAD_BEEF 0xDEADBEEF /**< Value used as error code on stack dump, can be used to identify stack location on stack unwind. */

NRF_BLE_GATT_DEF(m_gatt);           /**< GATT module instance. */
NRF_BLE_QWR_DEF(m_qwr);             /**< Context for the Queued Write module.*/
BLE_ADVERTISING_DEF(m_advertising); /**< Advertising module instance. */
BLE_EXG_DEF(m_exg);                 /**< ADS1292/EXG peripheral service instance. */
BLE_CTRL_DEF(m_ctrl);               /**< NAND Control & data readback service instance. */
#if IMU_ENABLED
BLE_IMU_DEF(m_imu);                 /**< IMU peripheral service instance. */
#endif

// Structs for ADS1292:
ads129x_info_t m_info;

uint16_t bytes_timeout_count = 0; // For BLE bytes counter
static ecg_session_t ecg;
static bool ecg_audit_published;
static bool sensor_wake(void) {
    /* Report a session start fault instead of terminating the BLE connection. */
    if (!ads1292_commands_ok()) {
        ecg.fault = ECG_FAULT_START_SPI;
        return false;
    }
    if (m_info.nChs == 0) {
        ecg.fault = ECG_FAULT_START_ID;
        return false;
    }
    if (!ads1292_recording_ready(&m_info)) {
        ecg.fault = ECG_FAULT_START_CONFIG;
        return false;
    }
    ads1292_wakeup();
    if (!ads1292_commands_ok()) {
        ecg.fault = ECG_FAULT_START_WAKE;
        return false;
    }
    return true;
}
static const ecg_port_t ecg_port = {
    bio_clock_now, bio_capture_enable, bio_capture_count, bio_capture_snapshot,
    bio_clock_service_wake, sensor_wake, ads1292_power_down,
    ads1292_read_begin, ads1292_read_pending, ads1292_read_take_timed, ads1292_read_cancel
};

#define DEVICE_INFO_SEND_TIMER_TIMEOUT 1000
static uint32_t device_info_last_sent_ms = 0;

static uint16_t m_conn_handle = BLE_CONN_HANDLE_INVALID; /**< Handle of the current connection. */

/* YOUR_JOB: Declare all services structure your application is using
 *  BLE_XYZ_DEF(m_xyz);
 */

// YOUR_JOB: Use UUIDs for service(s) used in your application.
static ble_uuid_t m_adv_uuids[] = /**< Universally unique service identifiers. */
{
    {BLE_UUID_DEVICE_INFORMATION_SERVICE, BLE_UUID_TYPE_BLE},
    {EXG_UUID_SERVICE, BLE_UUID_TYPE_VENDOR_BEGIN},
#if IMU_ENABLED
    {IMU_UUID_SERVICE, BLE_UUID_TYPE_VENDOR_BEGIN},
#endif
    {CTRL_UUID_SERVICE, BLE_UUID_TYPE_VENDOR_BEGIN},
};

static void advertising_start(bool erase_bonds);
__STATIC_INLINE uint32_t get_time_ms(uint32_t ticks);

/**@brief Callback function for asserts in the SoftDevice.
 *
 * @details This function will be called in case of an assert in the SoftDevice.
 *
 * @warning This handler is an example only and does not fit a final product. You need to analyze
 *          how your product is supposed to react in case of Assert.
 * @warning On assert from the SoftDevice, the system can only recover on reset.
 *
 * @param[in] line_num   Line number of the failing ASSERT call.
 * @param[in] file_name  File name of the failing ASSERT call.
 */
void assert_nrf_callback(uint16_t line_num, const uint8_t *p_file_name)
{
    app_error_handler(DEAD_BEEF, line_num, p_file_name);
}

/**@brief Function for handling Peer Manager events.
 *
 * @param[in] p_evt  Peer Manager event.
 */
static void pm_evt_handler(pm_evt_t const *p_evt)
{
    pm_handler_on_pm_evt(p_evt);
    pm_handler_disconnect_on_sec_failure(p_evt);
    pm_handler_flash_clean(p_evt);

    switch (p_evt->evt_id)
    {
    case PM_EVT_PEERS_DELETE_SUCCEEDED:
        advertising_start(false);
        break;

    default:
        break;
    }
}

/**@brief Function for the Timer initialization.
 *
 * @details Initializes the timer module. This creates and starts application timers.
 */
static void timers_init(void)
{
    // Initialize timer module.
    ret_code_t err_code = app_timer_init();
    APP_ERROR_CHECK(err_code);

    // Create timers.

    /* YOUR_JOB: Create any timers to be used by the application.
                 Below is an example of how to create a timer.
                 For every new timer needed, increase the value of the macro APP_TIMER_MAX_TIMERS by
                 one.
       ret_code_t err_code;
       err_code = app_timer_create(&m_app_timer_id, APP_TIMER_MODE_REPEATED, timer_timeout_handler);
       APP_ERROR_CHECK(err_code); */
}

/**@brief Function for the GAP initialization.
 *
 * @details This function sets up all the necessary GAP (Generic Access Profile) parameters of the
 *          device including the device name, appearance, and the preferred connection parameters.
 */
static void gap_params_init(void)
{
    ret_code_t err_code;
    ble_gap_conn_params_t gap_conn_params;
    ble_gap_conn_sec_mode_t sec_mode;

    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec_mode);

    err_code = sd_ble_gap_device_name_set(&sec_mode,
                                          (const uint8_t *)DEVICE_NAME,
                                          strlen(DEVICE_NAME));
    APP_ERROR_CHECK(err_code);

    /* YOUR_JOB: Use an appearance value matching the application's use case.
       err_code = sd_ble_gap_appearance_set(BLE_APPEARANCE_);
       APP_ERROR_CHECK(err_code); */

    memset(&gap_conn_params, 0, sizeof(gap_conn_params));

    gap_conn_params.min_conn_interval = MIN_CONN_INTERVAL;
    gap_conn_params.max_conn_interval = MAX_CONN_INTERVAL;
    gap_conn_params.slave_latency = SLAVE_LATENCY;
    gap_conn_params.conn_sup_timeout = CONN_SUP_TIMEOUT;

    err_code = sd_ble_gap_ppcp_set(&gap_conn_params);
    APP_ERROR_CHECK(err_code);
}


/**@brief GATT module event handler.
 */
static void gatt_evt_handler(nrf_ble_gatt_t * p_gatt, nrf_ble_gatt_evt_t const * p_evt)
{
    if (p_evt->evt_id == NRF_BLE_GATT_EVT_ATT_MTU_UPDATED)
    {
        ble_v3_mtu(p_evt->conn_handle, p_evt->params.att_mtu_effective);
        NRF_LOG_INFO("GATT ATT MTU on connection 0x%x changed to %d.",
                     p_evt->conn_handle,
                     p_evt->params.att_mtu_effective);
    }
}

/**@brief Function for initializing the GATT module.
 */
static void gatt_init(void)
{
    ret_code_t err_code = nrf_ble_gatt_init(&m_gatt, gatt_evt_handler);
    APP_ERROR_CHECK(err_code);
}

/**@brief Function for handling Queued Write Module errors.
 *
 * @details A pointer to this function will be passed to each service which may need to inform the
 *          application about an error.
 *
 * @param[in]   nrf_error   Error code containing information about what went wrong.
 */
static void nrf_qwr_error_handler(uint32_t nrf_error)
{
    APP_ERROR_HANDLER(nrf_error);
}

static uint16_t get_ads1292_sampling_rate(void) {
    switch (m_info.CONFIG1 & 0x07) {
        case 0:
            return 125;
        case 1: 
            return 250;
        case 2:
            return 500;
        case 3: 
            return 1000;
        case 4:
            return 2000;
        case 5:
            return 4000;
        case 6:
            return 8000;
        default:
            return 500;
    }
}

static void exg_write_handler(uint16_t conn_handle, ble_exg_t *p_exg, uint8_t *data, uint16_t length)
{
    NRF_LOG_INFO("Received %d bytes:", length);
    NRF_LOG_HEXDUMP_INFO(data, length);
    // Note: won't implement this here : we'll just use ble_ctrl to modify the main registers we need.
}

#if IMU_ENABLED
static void imu_write_handler(uint16_t conn_handle, ble_imu_t *p_imu, uint8_t *data, uint16_t length)
{
    NRF_LOG_INFO("Received %d bytes:", length);
    NRF_LOG_HEXDUMP_INFO(data, length);
    switch (data[0]) {
        case IMU_CMD_SAMPLING_RATE_DIVIDER: // Update sampling divider
            m_imu.sampling_divider = (uint16_t) data[1];
            NRF_LOG_INFO("[IMU] Updating sampling divider to: %d", m_imu.sampling_divider);
            break;
        default:
            break;
    }
}
#endif

__STATIC_INLINE bool check_data_length(uint16_t length, uint16_t expected_length)
{
    if (length != expected_length) {
        NRF_LOG_WARNING("Expected %d byte, received %d", expected_length, length);
    }
    return (length == expected_length);
}

__STATIC_INLINE void update_control_status(char *status, uint8_t length) {
    // Update ctrl_status_buffer:
    m_ctrl.ctrl_status_buffer[0] = CTRL_STAT_INFO_STRING;
    memcpy(&m_ctrl.ctrl_status_buffer[1], status, length);
    ble_ctrl_send_status(m_conn_handle, &m_ctrl, length + 1);
}

__STATIC_INLINE void update_control_peripherals(char *status, uint8_t length) {
    m_ctrl.ctrl_status_buffer[0] = CTRL_STAT_INFO_PERIPHERALS;
    memcpy(&m_ctrl.ctrl_status_buffer[1], status, length);
    ble_ctrl_send_status(m_conn_handle, &m_ctrl, length + 1);
}

__STATIC_INLINE void swap_bytes_int16(int16_t *value) {
    uint8_t *ptr = (uint8_t *) value; // Cast to uint8_t pointer type
    uint8_t temp = ptr[0];
    ptr[0] = ptr[1];
    ptr[1] = temp;
}

__STATIC_INLINE void reset_buffer_count(uint8_t *buffer_start) {
    buffer_start[0] = 0;
}

__STATIC_INLINE void increment_packet(uint8_t *buffer_start) {
    buffer_start[0] += 1;
}

void reset_counters(void) {
    // ADS drdy trigger count
    m_ctrl.ads_samples_count = 0;
    // Bytes Sent counter
    bytes_timeout_count = 0;
    m_ctrl.bytes_sent = 0;
    // Reset data buffers - starting at [1] (serial packet counter @ [0]).
    m_exg.data_buffer_count = BLE_EXG_PACKET_OFFSET;
#if IMU_ENABLED
    m_imu.data_buffer_count = BLE_EXG_PACKET_OFFSET;
    // Reset serial packet counter to zero
    reset_buffer_count(m_imu.data_buffer);
#endif
    reset_buffer_count(m_exg.exg_ch1_buffer);
    reset_buffer_count(m_exg.exg_ch2_buffer);
    // Setup buffers: 
    m_exg.exg_ch1_buffer[1] = 1;
    m_exg.exg_ch2_buffer[1] = 2;
}

void update_control_send_who_am_i(void) {
    if (m_info.nChs == 0) {
        recording_mode = RECORDING_MODE_DISABLED;
        char status[] = "ADS129x not found - check ckt/pinout!";
        update_control_status(status, strlen(status));
    }
#if IMU_ENABLED
    if (m_info.nChs == 1) { 
        char peripherals_info[] = "ADS1291|ICM20948"; 
        update_control_peripherals(peripherals_info, strlen(peripherals_info));        
    } 
    else if (m_info.nChs == 2) { 
        char peripherals_info[] = "ADS1292|ICM20948";
        update_control_peripherals(peripherals_info, strlen(peripherals_info));        
    }
#else
    if (m_info.nChs == 1) { 
        char peripherals_info[] = "ADS1291"; 
        update_control_peripherals(peripherals_info, strlen(peripherals_info));        
    } 
    else if (m_info.nChs == 2) { 
        char peripherals_info[] = "ADS1292";
        update_control_peripherals(peripherals_info, strlen(peripherals_info));        
    }
#endif
}

static void ctrl_write_handler(uint16_t conn_handle, ble_ctrl_t *p_ctrl, uint8_t *data, uint16_t length)
{
    NRF_LOG_INFO("Received %d bytes:", length);
    if (length == 0) return; 
    NRF_LOG_HEXDUMP_INFO(data, length);
    // Check first byte:
    switch (data[0]) {
    case CTRL_CMD_RTT_REQUEST:
        // Immediately send response
        m_ctrl.ctrl_status_buffer[0] = CTRL_STAT_RTT_REQUEST_ACK;
        ble_ctrl_send_status(m_conn_handle, &m_ctrl, 1);
        break;
    case CTRL_CMD_BLE_MODE1:
    case CTRL_CMD_BLE_MODE2:
        /* Legacy START cannot enable the v3 acquisition path. */
        break;
    case CTRL_CMD_BLE_PERIPHERAL_ACK:
        peripheral_info_sent = true;
        break;
    case CTRL_CMD_BLE_GET_INFO:
        {
            NRF_LOG_INFO("Rcvd request: CTRL_CMD_BLE_GET_INFO");
            update_control_send_who_am_i();
            NRF_LOG_INFO("Sending update: m_info.nChs=%d",m_info.nChs);
        } break;
    case CTRL_CMD_BLE_PAUSE:
        {
        recording_mode = RECORDING_MODE_DISABLED;
        char status[] = "BLE recording paused";
        update_control_status(status, strlen(status));
        }
        break;
    default:
        break;
    }
    /* Main owns sample buffers and drains an active SPI read before stopping. */
    if (recording_mode == RECORDING_MODE1) {
#if IMU_ENABLED
    uint16_t imu_sampling_rate = get_ads1292_sampling_rate() / m_imu.sampling_divider;
    switch (imu_sampling_rate) {
        case 25:
            m_imu.data_buffer_length = 12 + 1;
            break;
        case 50:
            m_imu.data_buffer_length = 24 + 1;
            break;
        case 125:
            m_imu.data_buffer_length = 60 + 1;
            break;
        case 250:
            m_imu.data_buffer_length = 120 + 1;
            break;
        default:
            m_imu.data_buffer_length = 240 + 1;
            break;
    }
    NRF_LOG_INFO("[IMU] Sampling Rate: %d", imu_sampling_rate);
#endif
    }
}

/**@brief Function for initializing services that will be used by the application.
 */
static void services_init(void)
{
    ret_code_t err_code;
    nrf_ble_qwr_init_t qwr_init = {0};

    // Initialize Queued Write Module.
    qwr_init.error_handler = nrf_qwr_error_handler;

    err_code = nrf_ble_qwr_init(&m_qwr, &qwr_init);
    APP_ERROR_CHECK(err_code);

    // Initialize EXG Service.
    ble_exg_init_t exg_init = {0};
    memset(&exg_init, 0, sizeof(exg_init));
    exg_init.exg_write_handler = exg_write_handler;

    err_code = ble_exg_init(&m_exg, &exg_init);
    APP_ERROR_CHECK(err_code);
    APP_ERROR_CHECK(ble_v3_init(m_exg.uuid_type));
    APP_ERROR_CHECK(ble_v3_stream_config(BIOIES_ECG_PACKET_BYTES, BIOIES_ECG_SEND_BUDGET)
                    ? NRF_SUCCESS : NRF_ERROR_INVALID_STATE);

#if IMU_ENABLED
    // Initialize IMU Service.
    ble_imu_init_t imu_init = {0};
    memset(&imu_init, 0, sizeof(imu_init));
    imu_init.imu_write_handler = imu_write_handler;

    err_code = ble_imu_init(&m_imu, &imu_init);
    APP_ERROR_CHECK(err_code);
#endif

    // Initialize CTRL Service.
    ble_ctrl_init_t ctrl_init = {0};
    memset(&ctrl_init, 0, sizeof(ctrl_init));
    ctrl_init.ctrl_write_handler = ctrl_write_handler;

    err_code = ble_ctrl_init(&m_ctrl, &ctrl_init);
    APP_ERROR_CHECK(err_code);
}

/**@brief Function for handling the Connection Parameters Module.
 *
 * @details This function will be called for all events in the Connection Parameters Module which
 *          are passed to the application.
 *          @note All this function does is to disconnect. This could have been done by simply
 *                setting the disconnect_on_fail config parameter, but instead we use the event
 *                handler mechanism to demonstrate its use.
 *
 * @param[in] p_evt  Event received from the Connection Parameters Module.
 */
static void on_conn_params_evt(ble_conn_params_evt_t *p_evt)
{
    ret_code_t err_code;

    if (p_evt->evt_type == BLE_CONN_PARAMS_EVT_FAILED)
    {
        // err_code = sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_CONN_INTERVAL_UNACCEPTABLE);
        // APP_ERROR_CHECK(err_code);
        char status[64];
        int32_t status_len = sprintf(status, "BLE_CONN_PARAMS_EVT_FAILED | code: %", err_code);
        update_control_status(status, status_len);
    }
}

/**@brief Function for handling a Connection Parameters error.
 *
 * @param[in] nrf_error  Error code containing information about what went wrong.
 */
static void conn_params_error_handler(uint32_t nrf_error)
{
    APP_ERROR_HANDLER(nrf_error);
}

/**@brief Function for initializing the Connection Parameters module.
 */
static void conn_params_init(void)
{
    ret_code_t err_code;
    ble_conn_params_init_t cp_init;

    memset(&cp_init, 0, sizeof(cp_init));

    cp_init.p_conn_params = NULL;
    cp_init.first_conn_params_update_delay = FIRST_CONN_PARAMS_UPDATE_DELAY;
    cp_init.next_conn_params_update_delay = NEXT_CONN_PARAMS_UPDATE_DELAY;
    cp_init.max_conn_params_update_count = MAX_CONN_PARAMS_UPDATE_COUNT;
    cp_init.start_on_notify_cccd_handle = BLE_GATT_HANDLE_INVALID;
    cp_init.disconnect_on_fail = false;
    cp_init.evt_handler = on_conn_params_evt;
    cp_init.error_handler = conn_params_error_handler;

    err_code = ble_conn_params_init(&cp_init);
    APP_ERROR_CHECK(err_code);
}

void timer_log_event_handler(nrf_timer_event_t event_type, void* p_context) {
    NRF_LOG_INFO("timer_log_event_handler - timeout!");
}

/**@brief Function for starting timers.
 */
static void application_timers_start(void)
{
    /*
        uint32_t err_code = NRF_SUCCESS;
        uint32_t time_ticks;
        nrf_drv_timer_config_t timer_cfg = NRF_DRV_TIMER_DEFAULT_CONFIG;
        err_code = nrf_drv_timer_init(&TIMER_LOG, &timer_cfg, timer_log_event_handler);
        APP_ERROR_CHECK(err_code);

        time_ticks = nrf_drv_timer_ms_to_ticks(&TIMER_LOG, (uint32_t) TIMER_LOG_TIMEOUT_MILLISECONDS);

        nrf_drv_timer_extended_compare(
             &TIMER_LOG, NRF_TIMER_CC_CHANNEL1, time_ticks, NRF_TIMER_SHORT_COMPARE1_CLEAR_MASK, true);

        nrf_drv_timer_enable(&TIMER_LOG);
        */
}

/**@brief Function for putting the nRF into sleep mode.
 *
 * @note This function will not return.
 */
static void sleep_mode_enter(void)
{
    ret_code_t err_code;
    // Go to system-off mode (this function will not return; wakeup will cause a reset).
    err_code = sd_power_system_off();
    NRF_LOG_INFO("sd_power_system_off return code: 0x%X", err_code);
    // Note this will return 8198 if in debug mode -> Make sure to disable for deployment
    if (err_code == 0x2006) { return; }
    APP_ERROR_CHECK(err_code);
}

/**@brief Function for handling advertising events.
 *
 * @details This function will be called for advertising events which are passed to the application.
 *
 * @param[in] ble_adv_evt  Advertising event.
 */
static void on_adv_evt(ble_adv_evt_t ble_adv_evt)
{
    ret_code_t err_code = NRF_SUCCESS;

    switch (ble_adv_evt)
    {
    case BLE_ADV_EVT_FAST:
        NRF_LOG_INFO("Fast advertising.");
        APP_ERROR_CHECK(err_code);
        break;

    case BLE_ADV_EVT_IDLE:
        advertising_start(false);
        //sleep_mode_enter();
        break;

    default:
        break;
    }
}

/**@brief Function for handling BLE events.
 *
 * @param[in]   p_ble_evt   Bluetooth stack event.
 * @param[in]   p_context   Unused.
 */
static void ble_evt_handler(ble_evt_t const *p_ble_evt, void *p_context)
{
    ble_v3_event(p_ble_evt);
    ret_code_t err_code = NRF_SUCCESS;

    switch (p_ble_evt->header.evt_id)
    {
    case BLE_GAP_EVT_DISCONNECTED:
        NRF_LOG_INFO("Disconnected.");
        m_conn_handle = BLE_CONN_HANDLE_INVALID;
        ble_connected = false;
        ecg_session_disconnected(&ecg);
        NRF_LOG_INFO("Disconnect Reason: 0x%X", p_ble_evt->evt.gap_evt.params.disconnected.reason);
        break;

    case BLE_GAP_EVT_CONNECTED:
        NRF_LOG_INFO("Connected.");
        APP_ERROR_CHECK(err_code);
        m_conn_handle = p_ble_evt->evt.gap_evt.conn_handle;
        err_code = nrf_ble_qwr_conn_handle_assign(&m_qwr, m_conn_handle);
        APP_ERROR_CHECK(err_code);
        ble_connected = true;
        device_info_last_sent_ms = get_time_ms(app_timer_cnt_get());
        break;

    case BLE_GAP_EVT_PHY_UPDATE_REQUEST:
    {
        NRF_LOG_DEBUG("PHY update request.");
        ble_gap_phys_t const phys =
        {
            .rx_phys = BLE_GAP_PHY_AUTO,
            .tx_phys = BLE_GAP_PHY_AUTO,
        };
        err_code = sd_ble_gap_phy_update(p_ble_evt->evt.gap_evt.conn_handle, &phys);
        APP_ERROR_CHECK(err_code);
    }
    break;

    case BLE_GATTS_EVT_SYS_ATTR_MISSING:
        err_code = sd_ble_gatts_sys_attr_set(m_conn_handle, NULL, 0, 0);
        APP_ERROR_CHECK(err_code);
        break;

    case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
        // Pairing not supported
        err_code = sd_ble_gap_sec_params_reply(m_conn_handle,
                                               BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP,
                                               NULL,
                                               NULL);
        APP_ERROR_CHECK(err_code);
        break;

    case BLE_GATTC_EVT_TIMEOUT:
        // Disconnect on GATT Client timeout event.
        NRF_LOG_DEBUG("GATT Client Timeout.");
        err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gattc_evt.conn_handle,
                                         BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        APP_ERROR_CHECK(err_code);
        ble_connected = false;
        break;

    case BLE_GATTS_EVT_TIMEOUT:
        // Disconnect on GATT Server timeout event.
        NRF_LOG_DEBUG("GATT Server Timeout.");
        err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gatts_evt.conn_handle,
                                         BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        APP_ERROR_CHECK(err_code);
        ble_connected = false;
        break;

    default:
        // No implementation needed.
        break;
    }
    
    if (!ble_connected) {
        peripheral_info_sent = false;
        device_info_last_sent_ms = 0;
        recording_mode = RECORDING_MODE_DISABLED;
        /* Buffer reset is deferred until main has consumed the active read. */
    }
}

/**@brief Function for initializing the BLE stack.
 *
 * @details Initializes the SoftDevice and the BLE event interrupt.
 */
static void ble_stack_init(void)
{
    ret_code_t err_code;

    err_code = nrf_sdh_enable_request();
    APP_ERROR_CHECK(err_code);

    // Configure the BLE stack using the default settings.
    // Fetch the start address of the application RAM.
    uint32_t ram_start = 0;
    err_code = nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
    APP_ERROR_CHECK(err_code);

    // Configure the maximum number of connections.
    ble_cfg_t ble_cfg;
    memset(&ble_cfg, 0x00, sizeof(ble_cfg));
    ble_cfg.gap_cfg.role_count_cfg.periph_role_count = BLE_GAP_ROLE_COUNT_PERIPH_DEFAULT; //is 1
    ble_cfg.gap_cfg.role_count_cfg.central_role_count = 0;
    ble_cfg.gap_cfg.role_count_cfg.central_sec_count = 0;
    err_code = sd_ble_cfg_set(BLE_GAP_CFG_ROLE_COUNT, &ble_cfg, ram_start);
    APP_ERROR_CHECK(err_code);

    // Configure the number of packets per connection event:
    memset(&ble_cfg, 0x00, sizeof(ble_cfg));
    ble_cfg.conn_cfg.conn_cfg_tag = CONN_CFG_TAG;
    ble_cfg.conn_cfg.params.gatts_conn_cfg.hvn_tx_queue_size = HVN_TX_QUEUE_SIZE;
    err_code = sd_ble_cfg_set(BLE_CONN_CFG_GATTS, &ble_cfg, ram_start);
    APP_ERROR_CHECK(err_code);

    // Configure the max ATT MTU
    memset(&ble_cfg, 0x00, sizeof(ble_cfg));
    ble_cfg.conn_cfg.conn_cfg_tag = CONN_CFG_TAG;
    ble_cfg.conn_cfg.params.gatt_conn_cfg.att_mtu = NRF_SDH_BLE_GATT_MAX_MTU_SIZE;
    err_code = sd_ble_cfg_set(BLE_CONN_CFG_GATT, &ble_cfg, ram_start);
    APP_ERROR_CHECK(err_code);

    // Configure the maximum event length
    memset(&ble_cfg, 0x00, sizeof(ble_cfg));
    ble_cfg.conn_cfg.conn_cfg_tag = CONN_CFG_TAG;
    ble_cfg.conn_cfg.params.gap_conn_cfg.event_length = 320;
    ble_cfg.conn_cfg.params.gap_conn_cfg.conn_count = BLE_GAP_CONN_COUNT_DEFAULT;
    err_code = sd_ble_cfg_set(BLE_CONN_CFG_GAP, &ble_cfg, ram_start);
    APP_ERROR_CHECK(err_code);

    // Enable BLE stack.
    err_code = nrf_sdh_ble_enable(&ram_start);
    APP_ERROR_CHECK(err_code);

    // Register a handler for BLE events.
    NRF_SDH_BLE_OBSERVER(m_ble_observer, APP_BLE_OBSERVER_PRIO, ble_evt_handler, NULL);
}

/**@brief Function for the Peer Manager initialization.
 */
static void peer_manager_init(void)
{
    ble_gap_sec_params_t sec_param;
    ret_code_t err_code;

    err_code = pm_init();
    APP_ERROR_CHECK(err_code);

    memset(&sec_param, 0, sizeof(ble_gap_sec_params_t));

    // Security parameters to be used for all security procedures.
    sec_param.bond = SEC_PARAM_BOND;
    sec_param.mitm = SEC_PARAM_MITM;
    sec_param.lesc = SEC_PARAM_LESC;
    sec_param.keypress = SEC_PARAM_KEYPRESS;
    sec_param.io_caps = SEC_PARAM_IO_CAPABILITIES;
    sec_param.oob = SEC_PARAM_OOB;
    sec_param.min_key_size = SEC_PARAM_MIN_KEY_SIZE;
    sec_param.max_key_size = SEC_PARAM_MAX_KEY_SIZE;
    sec_param.kdist_own.enc = 1;
    sec_param.kdist_own.id = 1;
    sec_param.kdist_peer.enc = 1;
    sec_param.kdist_peer.id = 1;

    err_code = pm_sec_params_set(&sec_param);
    APP_ERROR_CHECK(err_code);

    err_code = pm_register(pm_evt_handler);
    APP_ERROR_CHECK(err_code);
}

/**@brief Clear bond information from persistent storage.
 */
static void delete_bonds(void)
{
    ret_code_t err_code;

    NRF_LOG_INFO("Erase bonds!");

    err_code = pm_peers_delete();
    APP_ERROR_CHECK(err_code);
}

/**@brief Function for initializing the Advertising functionality.
 */
static void advertising_init(void)
{
    ret_code_t err_code;
    ble_advertising_init_t init;

    memset(&init, 0, sizeof(init));

    init.advdata.name_type = BLE_ADVDATA_FULL_NAME;
    init.advdata.include_appearance = true;
    init.advdata.flags = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;
    // init.advdata.uuids_complete.uuid_cnt = sizeof(m_adv_uuids) / sizeof(m_adv_uuids[0]);
    // init.advdata.uuids_complete.p_uuids  = m_adv_uuids;

    init.config.ble_adv_fast_enabled = true;
    init.config.ble_adv_fast_interval = APP_ADV_INTERVAL;
    init.config.ble_adv_fast_timeout = APP_ADV_DURATION;

    init.evt_handler = on_adv_evt;

    err_code = ble_advertising_init(&m_advertising, &init);
    APP_ERROR_CHECK(err_code);

    ble_advertising_conn_cfg_tag_set(&m_advertising, APP_BLE_CONN_CFG_TAG);
}

/**@brief Function for initializing the nrf log module.
 */
static void log_init(void)
{
    ret_code_t err_code = NRF_LOG_INIT(NULL);
    APP_ERROR_CHECK(err_code);

    NRF_LOG_DEFAULT_BACKENDS_INIT();
}

/**@brief Function for initializing power management.
 */
static void power_management_init(void)
{
    ret_code_t err_code;
    err_code = nrf_pwr_mgmt_init();
    APP_ERROR_CHECK(err_code);
}

__STATIC_INLINE uint32_t get_time_ms(uint32_t ticks) {
    return (uint32_t)((uint64_t)ticks * 1000u / APP_TIMER_CLOCK_FREQ);
}

void init_ads1292(void) {
    if (m_info.nChs > 0) {
        if (m_info.nChs < 2) {
            m_info.CH2SET = 0x81;
            m_info.RLD_SENS &= 0xF3;
        }
        // ads1292_update_registers(&m_info);
    }
    uint8_t sampling_rate_bits = ADS1291_2_REGDEFAULT_CONFIG1 & 0x07;
    switch (sampling_rate_bits) {
        case 0: //  125 Hz
            m_exg.data_buffer_length = 15 + BLE_EXG_PACKET_OFFSET;
            break;
        case 1: //  250 Hz
            m_exg.data_buffer_length = 30 + BLE_EXG_PACKET_OFFSET;
            break;
        case 2: //  500 Hz
            m_exg.data_buffer_length = 60 + BLE_EXG_PACKET_OFFSET;
            break;
        case 3: // 1000 Hz
            m_exg.data_buffer_length = 120 + BLE_EXG_PACKET_OFFSET;
            break;
        case 4: // 2000 Hz
            m_exg.data_buffer_length = 240 + BLE_EXG_PACKET_OFFSET;
            break;
        default: 
            m_exg.data_buffer_length = 246 + BLE_EXG_PACKET_OFFSET;
            break;
    }
}

/**@brief Function for handling the idle state (main loop).
 *
 * @details If there is no pending log operation, then sleep until next the next event occurs.
 */
static void idle_state_handle(void)
{
    uint8_t command = ble_v3_command();
    if (command == BIOIES_V3_START && ble_v3_ready() && ecg.state == ECG_READY) {
        init_ads1292();
        /* Serialize session state without blocking SPI completion IRQs. */
        APP_ERROR_CHECK(sd_nvic_DisableIRQ(GPIOTE_IRQn));
        bool started = ecg_session_start(&ecg);
        APP_ERROR_CHECK(sd_nvic_EnableIRQ(GPIOTE_IRQn));
        if (started) {
            recording_mode = RECORDING_MODE1;
            m_info.state = 1;
            ble_v3_status(BIOIES_V3_RUNNING);
        }
    }
    ble_v3_pump(&ecg.pipeline.tx);
    bool stop = command == BIOIES_V3_STOP || (m_info.state == 1 && recording_mode == RECORDING_MODE_DISABLED);
    APP_ERROR_CHECK(sd_nvic_DisableIRQ(GPIOTE_IRQn));
    bool accepted = ecg_session_poll(&ecg, stop, ble_v3_faulted());
    APP_ERROR_CHECK(sd_nvic_EnableIRQ(GPIOTE_IRQn));
    if (accepted) m_ctrl.ads_samples_count = ecg.pipeline.blocks.samples_accepted;
    if (ecg_session_restart_ready(&ecg) ||
        (ecg.state == ECG_READY && ble_v3_restart_requested())) NVIC_SystemReset();
    ble_v3_diagnostics(1, (uint8_t)ecg.fault, ecg.pipeline.tx.high_watermark, ADS1292_SAMPLING_RATE);
    if (ecg.state == ECG_DRAINING || ecg.state == ECG_COMPLETE) {
        if (m_info.state == 1) {
            m_info.state = 0;
            recording_mode = RECORDING_MODE_DISABLED;
            reset_counters();
        }
        if (!ecg_audit_published && !ble_v3_faulted()) {
            if (ecg.state == ECG_COMPLETE) {
                ble_v3_audit(1, ecg.pipeline.blocks.samples_accepted, ecg.pipeline.tx.accepted,
                             ecg.fault != ECG_FAULT_NONE);
                ble_v3_status(ecg.fault == ECG_FAULT_NONE ? BIOIES_V3_COMPLETE : BIOIES_V3_INCOMPLETE);
                ecg_audit_published = true;
            } else ble_v3_status(BIOIES_V3_DRAINING);
        }
    }
    if (ble_v3_faulted()) ble_v3_status(BIOIES_V3_TRANSPORT_FAULT);
    if (ble_connected && !peripheral_info_sent && !ble_v3_ready()) {
        uint32_t current_time_ms = get_time_ms(app_timer_cnt_get());
        if ((uint32_t)(current_time_ms - device_info_last_sent_ms) >= DEVICE_INFO_SEND_TIMER_TIMEOUT) {
            device_info_last_sent_ms = current_time_ms;
            update_control_send_who_am_i();
        }
    }
    if (NRF_LOG_PROCESS() == false) nrf_pwr_mgmt_run();
}

/**@brief Function for starting advertising.
 */
static void advertising_start(bool erase_bonds)
{
    if (erase_bonds == true)
    {
        delete_bonds();
        // Advertising is started by PM_EVT_PEERS_DELETED_SUCEEDED event
    }
    else
    {
        ret_code_t err_code = ble_advertising_start(&m_advertising, BLE_ADV_MODE_FAST);

        APP_ERROR_CHECK(err_code);
    }
}

void drdy_pin_handler(nrfx_gpiote_pin_t pin, nrf_gpiote_polarity_t action) {
    UNUSED_PARAMETER(action);
    /* Start DMA without waiting; main handles completed sample transmission. */
    if (pin == ADS1292_DRDY_PIN) ecg_session_on_drdy(&ecg);
}
#if IMU_ENABLED
void imu_init_gpio() {
    nrf_gpio_cfg_input(ICM20948_INT_PIN, NRF_GPIO_PIN_PULLUP);
    // Initialize GPOITE:
    ret_code_t err_code = NRF_SUCCESS;
    if (!nrf_drv_gpiote_is_init())
    {
        err_code = nrf_drv_gpiote_init();
    }
    APP_ERROR_CHECK(err_code);
    nrfx_gpiote_in_config_t in_config = NRFX_GPIOTE_CONFIG_IN_SENSE_HITOLO(true);
    in_config.is_watcher = true;
    in_config.pull = NRF_GPIO_PIN_NOPULL;
    err_code = nrf_drv_gpiote_in_init(ICM20948_INT_PIN, &in_config, drdy_pin_handler);
    APP_ERROR_CHECK(err_code);
    nrf_drv_gpiote_in_event_enable(ICM20948_INT_PIN, true);
}
#endif
void ads1292_init_gpio(void)
{
    nrf_gpio_cfg_output(ADS1292_PWDN_PIN);
    nrf_gpio_pin_clear(ADS1292_PWDN_PIN); // Powers down the ADS1292
    nrf_gpio_cfg_input(ADS1292_DRDY_PIN, NRF_GPIO_PIN_PULLUP);
    // Initialize GPIOTE:
    ret_code_t err_code = NRF_SUCCESS;
    if (!nrf_drv_gpiote_is_init())
    {
        err_code = nrf_drv_gpiote_init();
    }
// Print error code:
#if NAND_FLASH_DEBUG
    NRF_LOG_INFO("GPIOTE error code: %d", err_code);
#endif
    APP_ERROR_CHECK(err_code);
    nrfx_gpiote_in_config_t in_config = NRFX_GPIOTE_CONFIG_IN_SENSE_HITOLO(true);
    in_config.is_watcher = true;
    in_config.pull = NRF_GPIO_PIN_NOPULL;
    err_code = nrf_drv_gpiote_in_init(ADS1292_DRDY_PIN, &in_config, drdy_pin_handler);
    APP_ERROR_CHECK(err_code);
    nrf_drv_gpiote_in_event_enable(ADS1292_DRDY_PIN, true);
    ads1292_power_down();
}

static void status_led_start(void)
{
#if ECG_STATUS_LED_ENABLED
    /* SystemInit configures NFC pads as GPIO before entering main. */
    if ((NRF_UICR->NFCPINS & 1u) != 0u) {
        NRF_LOG_WARNING("Status LED skipped: pins 9/10 are configured for NFC.");
        return;
    }
    /* Active-low, matching PPG: blue off and green on. */
    nrf_gpio_pin_set(ECG_STATUS_LED_BLUE_PIN);
    nrf_gpio_pin_set(ECG_STATUS_LED_GREEN_PIN);
    nrf_gpio_cfg_output(ECG_STATUS_LED_BLUE_PIN);
    nrf_gpio_cfg_output(ECG_STATUS_LED_GREEN_PIN);
    nrf_gpio_pin_clear(ECG_STATUS_LED_GREEN_PIN);
#endif
}

/**@brief Function for application main entry.
 */
int main(void)
{
    bool erase_bonds = false;

    // Initialize.
    log_init();
    status_led_start();
    ecg_session_init(&ecg, &ecg_port);
    ads1292_read_stamp_source(bio_clock_now, bio_capture_count);
    timers_init();
    //buttons_leds_init(&erase_bonds);
    power_management_init();
    ble_stack_init();
    APP_ERROR_CHECK(bio_clock_init());
    ble_v3_clock_source(bio_clock_now);
    gap_params_init();
    gatt_init();
    advertising_init();
    services_init();
    conn_params_init();
    peer_manager_init();

    // Initialize Peripherals:
    // ADS1291 or ADS1292
    ads1292_init_gpio();
    NRF_LOG_FLUSH();
    memset(&m_info, 0, sizeof(ads129x_info_t));
    ads1292_initialize(&m_info);
    APP_ERROR_CHECK(bio_capture_init(nrf_drv_gpiote_in_event_addr_get(ADS1292_DRDY_PIN)));
    
    if (m_info.nChs > 0) {
        NRF_LOG_INFO("Number of channels available: %d", m_info.nChs);
    } else {
        NRF_LOG_ERROR("ERROR: ADS129x NOT DETECTED!");
    }

    // ICM20948
    // Init I2C Bus:
#if IMU_ENABLED
    uint32_t err_code = icm20948_init();
    err_code = icm20948_who_am_i();
    icm20948_set_bank(0x00);
    //icm20948_set_single_register(ADDR_ICM20948_PWR_MGMT_1, 0xC1 /*RESET*/);
    icm20948_write_default_registers();
    NRF_LOG_FLUSH();
    icm20948_set_bank(0x02);
    NRF_LOG_FLUSH();
    // GYRO ODR = 1125 Hz / (1+GYRO_SMPLRT_DIV). e.g. for ODR = 25Hz, 1+GYRO_SMPLRT_DIV = 45Hz, so GYRO_SMPLRT_DIV = 0x2C (44)
    //icm20948_set_single_register(0x00 /*GYRO_SMPLRT_DIV*/, 0x2C /*ODR = 25Hz*/);
    icm20948_set_single_register(0x01 /*GYRO_CONFIG_1*/, 0x07 /*FSR: ±2000dps; DPLF enabled*/);
    //icm20948_set_single_register(0x11 /*ACCEL_SMPLRT_DIV*/, 0x2C /*ODR = 25Hz*/);
    icm20948_set_single_register(0x14 /*ACCEL_CONFIG*/, 0x07 /*FSR: ±16g; DPLF enabled*/);
    // Set USER_BANK = 0 for reading ACCEL/GYRO data
    icm20948_set_bank(0x00);
    NRF_LOG_FLUSH();
    m_imu.sampling_divider = ICM20948_SAMPLING_DIVIDER;

    // TODO: MOVE THIS (only remove from sleep in recording mode). 
    // Remove device from sleep mode:
    icm20948_set_single_register(ADDR_ICM20948_PWR_MGMT_1, 0x01);
#endif
    // Initialize all counters to zero:
    reset_counters();    
    
    // Start execution.
    NRF_LOG_INFO("Starting BioIES ExG.");
    //application_timers_start();

    advertising_start(erase_bonds);

    // Enter main loop.
    for (;;)
    {
        idle_state_handle();
    }
}

/**
 * @}
 */
