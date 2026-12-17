#include "ble_v3.h"
#include "ble_srv_common.h"
#include "app_util_platform.h"
#include "nrf_soc.h"
#include "nrf_delay.h"
#include <string.h>

static ble_gatts_char_handles_t data_handle, control_handle, status_handle;
static ble_gatts_char_handles_t audit_handle;
static ble_gatts_char_handles_t clock_handle;
static uint8_t clock_value[40];
static uint8_t boot_id[16];
static bool (*clock_source)(uint64_t *);
static volatile bool terminal;
static volatile bool restart_requested;
static volatile uint8_t first_link_fault;
static bool clock_pending;
static uint16_t required_mtu = 85;
static uint8_t send_budget = 1;

static void link_fault(uint8_t reason)
{
    CRITICAL_REGION_ENTER();
    if (!first_link_fault) first_link_fault = reason;
    terminal = true;
    CRITICAL_REGION_EXIT();
}

void ble_v3_clock_source(bool (*read_tick)(uint64_t *)) { clock_source = read_tick; }

static void clock_request(ble_gatts_evt_write_t const *write)
{
    if (write->len != 8 || write->data[0] != 3 || write->data[1] || write->data[2] || write->data[3]) return;
    uint64_t received = 0;
    bool valid = clock_source && clock_source(&received);
    memset(clock_value, 0, sizeof(clock_value));
    clock_value[0] = 3;
    clock_value[1] = valid ? 1 : 0;
    clock_value[2] = 2; /* Read-response preparation timestamp, not radio TX. */
    memcpy(clock_value + 24, boot_id, sizeof(boot_id));
    memcpy(clock_value + 4, write->data + 4, 4);
    for (unsigned i = 0; i < 8; ++i) {
        clock_value[8+i] = (uint8_t)(received >> (8*i));
    }
    clock_pending = true;
}

static void clock_read(uint16_t conn, ble_gatts_evt_read_t const *read)
{
    ble_gatts_rw_authorize_reply_params_t reply = {0};
    reply.type = BLE_GATTS_AUTHORIZE_TYPE_READ;
    if (read->offset != 0) {
        reply.params.read.gatt_status = BLE_GATT_STATUS_ATTERR_INVALID_OFFSET;
    } else {
        uint64_t prepared = 0, received = 0;
        for (unsigned i = 0; i < 8; ++i) received |= (uint64_t)clock_value[8+i] << (8*i);
        bool valid = clock_pending && clock_value[1] && clock_source &&
            clock_source(&prepared) && prepared >= received;
        clock_value[1] = valid ? 1 : 0;
        for (unsigned i = 0; i < 8; ++i) clock_value[16+i] = (uint8_t)(prepared >> (8*i));
        reply.params.read.gatt_status = BLE_GATT_STATUS_SUCCESS;
        reply.params.read.update = 1;
        reply.params.read.len = sizeof(clock_value);
        reply.params.read.p_data = clock_value;
        clock_pending = false;
    }
    if (sd_ble_gatts_rw_authorize_reply(conn, &reply) != NRF_SUCCESS)
        link_fault(BIOIES_LINK_CLOCK_REPLY_FAILED);
}
static uint8_t audit_value[24];
static volatile uint16_t connection = BLE_CONN_HANDLE_INVALID;
static volatile uint16_t effective_mtu = 23;
static volatile bool subscribed, active_session, ready_event;
static volatile uint8_t command;
static uint8_t status_value[8] = {3, 0};

uint32_t ble_v3_init(uint8_t uuid_type)
{
    /* Once per boot, after SoftDevice startup. No deterministic fallback. */
    uint32_t random_result = NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES;
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        random_result = sd_rand_application_vector_get(boot_id, sizeof(boot_id));
        if (random_result != NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES) break;
        nrf_delay_ms(1);
    }
    if (random_result != NRF_SUCCESS) return random_result;
    uint8_t nonzero = 0;
    for (unsigned i = 0; i < sizeof(boot_id); ++i) nonzero |= boot_id[i];
    if (!nonzero) return NRF_ERROR_INVALID_STATE;
    uint16_t service;
    ble_uuid_t uuid = {0xE300, uuid_type};
    uint32_t result = sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &uuid, &service);
    if (result != NRF_SUCCESS) return result;
    ble_add_char_params_t params = {0};
    params.uuid = 0xE301;
    params.uuid_type = uuid_type;
    params.max_len = BIOIES_MAX_PACKET_BYTES;
    params.is_var_len = true;
    params.char_props.notify = 1;
    params.cccd_write_access = SEC_OPEN;
    result = characteristic_add(service, &params, &data_handle);
    if (result != NRF_SUCCESS) return result;
    memset(&params, 0, sizeof(params));
    params.uuid = 0xE302;
    params.uuid_type = uuid_type;
    params.max_len = params.init_len = 2;
    params.char_props.write = 1;
    params.write_access = SEC_OPEN;
    result = characteristic_add(service, &params, &control_handle);
    if (result != NRF_SUCCESS) return result;
    memset(&params, 0, sizeof(params));
    params.uuid = 0xE303;
    params.uuid_type = uuid_type;
    params.max_len = params.init_len = sizeof(status_value);
    params.p_init_value = status_value;
    params.char_props.read = 1;
    params.read_access = SEC_OPEN;
    result = characteristic_add(service, &params, &status_handle);
    if (result != NRF_SUCCESS) return result;
    params.uuid = 0xE304;
    params.max_len = params.init_len = sizeof(audit_value);
    params.p_init_value = audit_value;
    result = characteristic_add(service, &params, &audit_handle);
    if (result != NRF_SUCCESS) return result;
    params.uuid = 0xE305;
    params.max_len = params.init_len = sizeof(clock_value);
    params.p_init_value = clock_value;
    params.is_var_len = true;
    params.char_props.write = 1;
    params.write_access = SEC_OPEN;
    params.is_defered_read = true;
    return characteristic_add(service, &params, &clock_handle);
}

void ble_v3_audit(uint32_t stream, uint64_t samples, uint64_t packets, bool faulted)
{
    uint8_t bytes[24] = {3, faulted ? 1 : 0, 0, 0};
    for (unsigned i = 0; i < 4; ++i) bytes[4+i] = (uint8_t)(stream >> (8*i));
    for (unsigned i = 0; i < 8; ++i) {
        bytes[8+i] = (uint8_t)(samples >> (8*i));
        bytes[16+i] = (uint8_t)(packets >> (8*i));
    }
    if (memcmp(bytes, audit_value, sizeof(bytes)) == 0) return;
    ble_gatts_value_t value = { .len = sizeof(bytes), .offset = 0, .p_value = bytes };
    if (sd_ble_gatts_value_set(BLE_CONN_HANDLE_INVALID, audit_handle.value_handle, &value) != NRF_SUCCESS) {
        link_fault(BIOIES_LINK_AUDIT_FAILED);
        return;
    }
    memcpy(audit_value, bytes, sizeof(bytes));
}

void ble_v3_mtu(uint16_t handle, uint16_t mtu)
{
    if (handle == connection) effective_mtu = mtu;
}

bool ble_v3_ready(void)
{
    return !terminal && connection != BLE_CONN_HANDLE_INVALID && subscribed && effective_mtu >= required_mtu;
}

bool ble_v3_stream_config(uint16_t packet_bytes, uint8_t budget)
{
    if (connection != BLE_CONN_HANDLE_INVALID || packet_bytes == 0 ||
        packet_bytes > BIOIES_MAX_PACKET_BYTES || budget == 0 || budget > 3) return false;
    required_mtu = packet_bytes + 3u;
    send_budget = budget;
    return true;
}

bool ble_v3_faulted(void) { return terminal; }
bool ble_v3_restart_requested(void) { return restart_requested; }

void ble_v3_event(ble_evt_t const *event)
{
    switch (event->header.evt_id) {
    case BLE_GAP_EVT_CONNECTED:
        connection = event->evt.gap_evt.conn_handle;
        effective_mtu = 23;
        subscribed = false;
        command = 0;
        clock_pending = false;
        break;
    case BLE_GAP_EVT_DISCONNECTED:
        if (active_session || terminal) {
            restart_requested = true;
            if (active_session) link_fault(BIOIES_LINK_DISCONNECTED);
        }
        connection = BLE_CONN_HANDLE_INVALID;
        subscribed = false;
        command = 2;
        break;
    case BLE_GATTS_EVT_HVN_TX_COMPLETE:
        ready_event = true;
        break;
    case BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST: {
        ble_gatts_evt_rw_authorize_request_t const *request = &event->evt.gatts_evt.params.authorize_request;
        if (request->type == BLE_GATTS_AUTHORIZE_TYPE_READ && request->request.read.handle == clock_handle.value_handle)
            clock_read(event->evt.gatts_evt.conn_handle, &request->request.read);
        break;
    }
    case BLE_GATTS_EVT_WRITE: {
        ble_gatts_evt_write_t const *write = &event->evt.gatts_evt.params.write;
        if (write->offset != 0 || write->op != BLE_GATTS_OP_WRITE_REQ) break;
        if (write->handle == clock_handle.value_handle) { clock_request(write); break; }
        if (write->len != 2) break;
        if (write->handle == data_handle.cccd_handle) {
            subscribed = ble_srv_is_notification_enabled(write->data);
            if (!subscribed && active_session) { link_fault(BIOIES_LINK_UNSUBSCRIBED); command = 2; }
        } else if (write->handle == control_handle.value_handle && write->data[0] == 3) {
            if (write->data[1] == 2) command = 2;
            else if (write->data[1] == 1 && !active_session && ble_v3_ready() && command == 0)
                command = 1;
        }
        break;
    }
    default: break;
    }
}

uint8_t ble_v3_command(void)
{
    uint8_t result;
    CRITICAL_REGION_ENTER();
    result = command;
    command = 0;
    CRITICAL_REGION_EXIT();
    return result;
}

void ble_v3_status(uint8_t status)
{
    if (status == 2) active_session = true;
    if (status == 4) link_fault(BIOIES_LINK_SESSION_FAILED);
    if (status_value[1] == status && status_value[5] == first_link_fault) return;
    status_value[1] = status;
    status_value[5] = first_link_fault;
    ble_gatts_value_t value = { .len = sizeof(status_value), .offset = 0, .p_value = status_value };
    if (sd_ble_gatts_value_set(BLE_CONN_HANDLE_INVALID, status_handle.value_handle, &value) != NRF_SUCCESS)
        link_fault(BIOIES_LINK_STATUS_FAILED);
}

void ble_v3_diagnostics(uint8_t sensor, uint8_t fault, uint8_t queue_high, uint16_t rate_hz)
{
    uint8_t details[6] = {sensor, fault, queue_high, first_link_fault, (uint8_t)rate_hz, (uint8_t)(rate_hz >> 8)};
    if (memcmp(status_value + 2, details, sizeof(details)) == 0) return;
    memcpy(status_value + 2, details, sizeof(details));
    ble_gatts_value_t value = {.len = sizeof(status_value), .offset = 0, .p_value = status_value};
    if (sd_ble_gatts_value_set(BLE_CONN_HANDLE_INVALID, status_handle.value_handle, &value) != NRF_SUCCESS)
        link_fault(BIOIES_LINK_DIAGNOSTICS_FAILED);
}

static bool pump_locked(tx_queue_t *queue)
{
    bool ready;
    CRITICAL_REGION_ENTER();
    ready = ready_event;
    ready_event = false;
    CRITICAL_REGION_EXIT();
    if (ready) (void)tx_queue_on_ready(queue);
    if (!ble_v3_ready() || !active_session) return false;
    tx_lease_t lease;
    if (tx_queue_begin(queue, &lease) != TX_OK) return false;
    uint16_t length = (uint16_t)lease.length;
    ble_gatts_hvx_params_t params = {0};
    params.handle = data_handle.value_handle;
    params.type = BLE_GATT_HVX_NOTIFICATION;
    params.p_data = lease.bytes;
    params.p_len = &length;
    uint32_t result = sd_ble_gatts_hvx(connection, &params);
    tx_outcome_t outcome = result == NRF_SUCCESS && length == lease.length ? TX_ACCEPTED :
        result == NRF_ERROR_RESOURCES ? TX_NO_RESOURCES : TX_FATAL;
    (void)tx_queue_finish(queue, &lease, outcome);
    if (outcome == TX_FATAL) {
        link_fault(BIOIES_LINK_SEND_FAILED);
        ble_v3_status(4);
    }
    return outcome == TX_ACCEPTED;
}

void ble_v3_pump(tx_queue_t *queue)
{
    /* Allow acquisition IRQs between bounded stack calls. */
    for (unsigned attempt = 0; attempt < send_budget; ++attempt) {
        bool accepted;
        CRITICAL_REGION_ENTER();
        accepted = pump_locked(queue);
        CRITICAL_REGION_EXIT();
        if (!accepted) break;
    }
}
