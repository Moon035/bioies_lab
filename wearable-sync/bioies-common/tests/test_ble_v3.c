#include "ble_v3.h"
#include "ble_srv_common.h"
#include "nrf_soc.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t send_result;
static unsigned attempts;
static uint8_t sent[244];
static uint8_t audit_bytes[24];
static uint8_t clock_bytes[40];
static uint8_t status_bytes[8];
static unsigned random_calls;
static unsigned random_waits;
static uint32_t random_error;
static bool random_zero;
static uint16_t read_status;
static uint32_t reply_error, value_error;
uint32_t sd_ble_gatts_rw_authorize_reply(uint16_t conn, const ble_gatts_rw_authorize_reply_params_t *params)
{
    assert(conn == 7 && params->type == BLE_GATTS_AUTHORIZE_TYPE_READ);
    read_status = params->params.read.gatt_status;
    if (read_status == BLE_GATT_STATUS_SUCCESS) {
        assert(params->params.read.update && params->params.read.len == 40);
        memcpy(clock_bytes, params->params.read.p_data, 40);
    }
    return reply_error;
}
static void read_value(uint16_t offset)
{
    ble_evt_t e = {0};
    e.header.evt_id = BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST;
    e.evt.gatts_evt.conn_handle = 7;
    e.evt.gatts_evt.params.authorize_request.type = BLE_GATTS_AUTHORIZE_TYPE_READ;
    e.evt.gatts_evt.params.authorize_request.request.read = (ble_gatts_evt_read_t){0xE305, offset};
    ble_v3_event(&e);
}
uint32_t sd_rand_application_vector_get(uint8_t *buffer, uint8_t length)
{
    ++random_calls;
    if (random_calls <= random_waits) return NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES;
    if (random_error) return random_error;
    for (unsigned i=0;i<length;++i) buffer[i]=random_zero ? 0 : (uint8_t)(i+1);
    return 0;
}
static uint64_t tick;
static bool read_clock(uint64_t *value) { *value = ++tick; return true; }
uint32_t sd_ble_gatts_service_add(uint8_t type, const ble_uuid_t *uuid, uint16_t *handle)
{ (void)type; assert(uuid->uuid == 0xE300); *handle=1; return 0; }
uint32_t characteristic_add(uint16_t service, const ble_add_char_params_t *params, ble_gatts_char_handles_t *handles)
{ (void)service; if (params->uuid == 0xE305) assert(params->is_defered_read);
  handles->value_handle=params->uuid; handles->cccd_handle=0xE306; return 0; }
uint32_t sd_ble_gatts_value_set(uint16_t conn, uint16_t handle, const ble_gatts_value_t *value)
{ (void)conn; assert((handle==0xE303 && value->len==8) || (handle==0xE304 && value->len==24) || (handle==0xE305 && value->len==40));
  if (value_error) return value_error;
  if (handle==0xE305) memcpy(clock_bytes,value->p_value,40);
  if (handle==0xE303) memcpy(status_bytes,value->p_value,8);
  if (handle==0xE304) memcpy(audit_bytes,value->p_value,24); return 0; }
uint32_t sd_ble_gatts_hvx(uint16_t conn, const ble_gatts_hvx_params_t *params)
{ assert(conn==7 && params->handle==0xE301); ++attempts; memcpy(sent,params->p_data,*params->p_len); return send_result; }
static void event(uint16_t id)
{ ble_evt_t e={0}; e.header.evt_id=id; e.evt.gap_evt.conn_handle=7; ble_v3_event(&e); }
static void write_value(uint16_t handle, uint8_t a, uint8_t b)
{ ble_evt_t e={0}; e.header.evt_id=BLE_GATTS_EVT_WRITE;
  e.evt.gatts_evt.params.write=(ble_gatts_evt_write_t){handle,0,2,BLE_GATTS_OP_WRITE_REQ,{a,b}};
  ble_v3_event(&e); }
int main(int argc, char **argv)
{
    const int scenario = argc > 1 ? atoi(argv[1]) : 0;
    random_waits=100;
    assert(ble_v3_init(2)==NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES);
    assert(random_calls==100);
    random_calls=0; random_waits=0; random_error=77;
    assert(ble_v3_init(2)==77 && random_calls==1);
    random_calls=0; random_error=0; random_zero=true;
    assert(ble_v3_init(2)==NRF_ERROR_INVALID_STATE);
    random_calls=0; random_zero=false; random_waits=2;
    assert(ble_v3_init(2)==0);
    assert(random_calls==3);
    ble_v3_audit(7,100,10,false);
    assert(audit_bytes[0]==3 && audit_bytes[1]==0 && audit_bytes[4]==7 && audit_bytes[8]==100 && audit_bytes[16]==10);
    ble_v3_audit(7,UINT64_C(0x0102030405060708),10,true);
    assert(audit_bytes[1]==1 && audit_bytes[8]==8 && audit_bytes[15]==1);
    assert(!ble_v3_stream_config(245, 3));
    assert(!ble_v3_stream_config(132, 4));
    assert(ble_v3_stream_config(132, 3));
    event(BLE_GAP_EVT_CONNECTED);
    assert(!ble_v3_stream_config(82, 1));
    ble_v3_clock_source(read_clock);
    ble_evt_t clock_event = {0};
    clock_event.header.evt_id = BLE_GATTS_EVT_WRITE;
    clock_event.evt.gatts_evt.params.write = (ble_gatts_evt_write_t){0xE305,0,8,BLE_GATTS_OP_WRITE_REQ,{3,0,0,0,7,0,0,0}};
    ble_v3_event(&clock_event);
    assert(tick == 1); /* No response timestamp until the read arrives. */
    tick = 100;
    read_value(1); assert(read_status == BLE_GATT_STATUS_ATTERR_INVALID_OFFSET && tick == 100);
    read_value(0);
    assert(clock_bytes[0]==3 && clock_bytes[1]==1 && clock_bytes[4]==7);
    assert(clock_bytes[8]==1 && clock_bytes[16]==101);
    assert(clock_bytes[2]==2 && clock_bytes[24]==1 && clock_bytes[39]==16);
    read_value(0); assert(clock_bytes[1] == 0); /* No stale response replay. */
    clock_event.evt.gatts_evt.params.write.data[1]=1;
    ble_v3_event(&clock_event); assert(tick==101);
    ble_v3_clock_source(NULL);
    clock_event.evt.gatts_evt.params.write.data[1]=0;
    ble_v3_event(&clock_event); read_value(0); assert(clock_bytes[1]==0);
    ble_v3_clock_source(read_clock);
    write_value(0xE302,3,1); assert(ble_v3_command()==0);
    write_value(0xE306,1,0);
    ble_v3_mtu(7,134); assert(!ble_v3_ready());
    ble_v3_mtu(7,135); assert(ble_v3_ready());
    write_value(0xE302,2,1); assert(ble_v3_command()==0);
    write_value(0xE302,3,1); assert(ble_v3_command()==1);
    assert(ble_v3_command()==0);
    ble_v3_status(2);
    ble_v3_diagnostics(1,4,3,250);
    assert(status_bytes[1]==2 && status_bytes[2]==1 && status_bytes[3]==4 &&
           status_bytes[4]==3 && status_bytes[6]==250 && status_bytes[7]==0);
    tx_queue_t queue; tx_queue_init(&queue);
    const uint8_t bytes[]={3,4,5};
    assert(tx_queue_push(&queue,bytes,sizeof(bytes))==TX_OK);
    send_result=NRF_ERROR_RESOURCES;
    ble_v3_pump(&queue); assert(queue.count==1 && queue.blocked && attempts==1);
    ble_v3_pump(&queue); assert(attempts==1);
    event(BLE_GATTS_EVT_HVN_TX_COMPLETE); send_result=0;
    ble_v3_pump(&queue); assert(queue.count==0 && queue.accepted==1 && attempts==2);
    assert(memcmp(sent,bytes,sizeof(bytes))==0);
    /* A pass sends at most three packets and retains order under pressure. */
    for (unsigned i = 0; i < 5; ++i) {
        uint8_t packet[] = {3, 4, (uint8_t)i};
        assert(tx_queue_push(&queue, packet, sizeof(packet)) == TX_OK);
    }
    unsigned previous = attempts;
    ble_v3_pump(&queue);
    assert(attempts == previous + 3 && queue.count == 2 && sent[2] == 2);
    send_result = NRF_ERROR_RESOURCES;
    ble_v3_pump(&queue);
    assert(attempts == previous + 4 && queue.count == 2 && queue.blocked);
    ble_v3_pump(&queue); assert(attempts == previous + 4);
    event(BLE_GATTS_EVT_HVN_TX_COMPLETE); send_result = 0;
    ble_v3_pump(&queue);
    assert(queue.count == 0 && sent[2] == 4 && attempts == previous + 6);
    assert(tx_queue_push(&queue,bytes,sizeof(bytes))==TX_OK);
    if (scenario != 0) {
        uint8_t cause;
        if (scenario == 1) {
            send_result = 77; ble_v3_pump(&queue); cause = BIOIES_LINK_SEND_FAILED;
        } else if (scenario == 2) {
            write_value(0xE306,0,0); cause = BIOIES_LINK_UNSUBSCRIBED;
        } else if (scenario == 3) {
            reply_error = 77; ble_v3_event(&clock_event); read_value(0);
            cause = BIOIES_LINK_CLOCK_REPLY_FAILED;
        } else {
            value_error = 77; ble_v3_diagnostics(1,4,4,250); value_error = 0;
            cause = BIOIES_LINK_DIAGNOSTICS_FAILED;
        }
        assert(ble_v3_faulted() && queue.count == 1);
        event(BLE_GAP_EVT_DISCONNECTED);
        assert(ble_v3_restart_requested());
        ble_v3_status(4);
        assert(status_bytes[5] == cause);
        printf("PASS: first transport fault retained, scenario %d\n",scenario);
        return 0;
    }
    event(BLE_GAP_EVT_DISCONNECTED); assert(ble_v3_faulted());
    assert(ble_v3_restart_requested());
    ble_v3_status(4);
    assert(status_bytes[5] == BIOIES_LINK_DISCONNECTED);
    ble_v3_diagnostics(1,0,1,250);
    assert(status_bytes[5] == BIOIES_LINK_DISCONNECTED);
    event(BLE_GAP_EVT_CONNECTED); ble_v3_mtu(7,85); write_value(0xE306,1,0);
    write_value(0xE302,3,1); assert(ble_v3_command()==0);
    previous = attempts;
    ble_v3_pump(&queue); assert(queue.count==1 && attempts==previous);
    puts("PASS: v3 start gates, resource retry, packet retention, reconnect isolation");
}
