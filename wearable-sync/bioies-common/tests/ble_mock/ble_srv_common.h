#include "ble.h"
#define SEC_OPEN 1
typedef struct {
    uint16_t uuid, max_len, init_len;
    uint8_t uuid_type, cccd_write_access, write_access, read_access;
    bool is_var_len, is_defered_read;
    uint8_t *p_init_value;
    struct { unsigned notify, write, read; } char_props;
} ble_add_char_params_t;
uint32_t characteristic_add(uint16_t service, const ble_add_char_params_t *params, ble_gatts_char_handles_t *handles);
static inline bool ble_srv_is_notification_enabled(const uint8_t *data) { return (data[0] & 1) != 0; }
