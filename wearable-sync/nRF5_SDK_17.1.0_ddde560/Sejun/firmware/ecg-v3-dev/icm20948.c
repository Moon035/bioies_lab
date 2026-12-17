#include "icm20948.h"
#include "app_error.h"
#include "app_util_platform.h"
#include "nrf_drv_twi.h"
#include "nrf_log.h"
#include "nrf_delay.h"

// Array of default registers:
uint8_t icm20948_default_registers[] = {
    DEFVAL_ICM20948_USER_CTRL,
    DEFVAL_ICM20948_LP_CONFIG,
    DEFVAL_ICM20948_PWR_MGMT_1,
    DEFVAL_ICM20948_PWR_MGMT_2,
    DEFVAL_ICM20948_INT_PIN_CFG,
    DEFVAL_ICM20948_INT_ENABLE,
    DEFVAL_ICM20948_INT_ENABLE_1,
    DEFVAL_ICM20948_INT_ENABLE_2,
    DEFVAL_ICM20948_INT_ENABLE_3};

// TWI Instance:
static const nrf_drv_twi_t m_twi = NRF_DRV_TWI_INSTANCE(1);

static volatile bool m_xfer_done = false;

// TWI event handler:
void twi_handler(nrf_drv_twi_evt_t const *p_event, void *p_context)
{
    switch (p_event->type)
    {
    case NRF_DRV_TWI_EVT_DONE:
        m_xfer_done = true;
        NRF_LOG_DEBUG("p_event->xfer_desc.type: %d", p_event->xfer_desc.type);
        break;
    case NRF_DRV_TWI_EVT_ADDRESS_NACK:
        NRF_LOG_INFO("[TWI_1] - ADDRESS NACK");
        break;
    case NRF_DRV_TWI_EVT_DATA_NACK:
        NRF_LOG_INFO("[TWI_1] - DATA NACK");
        break;
    default:
        break;
    }
}

uint32_t icm20948_init(void) {
    uint32_t err_code;

    // Initialize TWI:
    nrf_drv_twi_config_t twi_config = NRF_DRV_TWI_DEFAULT_CONFIG;
    twi_config.scl = ICM20948_SCL_PIN;
    twi_config.sda = ICM20948_SDA_PIN;
    twi_config.frequency = NRF_DRV_TWI_FREQ_400K;
    twi_config.clear_bus_init = true;
    twi_config.interrupt_priority = APP_IRQ_PRIORITY_HIGH;
    err_code = nrf_drv_twi_init(&m_twi, &twi_config, twi_handler, NULL);
    APP_ERROR_CHECK(err_code);
    nrf_drv_twi_enable(&m_twi);
    nrf_delay_ms(40);
    NRF_LOG_INFO("[TWI] TWI Enabled");
    
    return NRF_SUCCESS;
}

void icm20948_uninit(void) {
    nrf_drv_twi_disable(&m_twi);
    nrf_drv_twi_uninit(&m_twi);
    NRF_LOG_INFO("[TWI] TWI Disabled");
}

uint32_t icm20948_who_am_i(void) {
    uint32_t err_code;
    m_xfer_done = false;
    
    uint8_t tx_data[1];
    tx_data[0] = 0x00; //Register Address, UB0, WHO_AM_I
    uint8_t who_am_i[1] = {0x00};
    err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);

    m_xfer_done = false;
    err_code = nrf_drv_twi_rx(&m_twi, ICM20948_I2C_ADDRESS, who_am_i, sizeof(who_am_i));
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);

    NRF_LOG_INFO("[ICM20948] WHO_AM_I: 0x%X", who_am_i[0]);
    if (who_am_i[0] != 0xEA) {
        return NRF_ERROR_NOT_FOUND;
    }
    return NRF_SUCCESS;
}

void icm20948_set_bank(uint8_t bank) {
    m_xfer_done = false;
    uint8_t tx_data[2] = {0x00, 0x00};
    tx_data[0] = 0x7F;
    tx_data[1] = (bank << 4);
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    while (!m_xfer_done);
    NRF_LOG_INFO("[ICM20948] Set Bank: %d", bank);   
}

void icm20948_set_single_register(uint8_t reg_addr, uint8_t new_value) {
    m_xfer_done = false;
    uint8_t tx_data[2] = {0x00, 0x00};
    tx_data[0] = reg_addr;
    tx_data[1] = new_value;
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);
    NRF_LOG_INFO("[ICM20948] Set Register: 0x%X, Value: 0x%X", reg_addr, new_value);
}

void icm20948_write_default_registers(void) {
    m_xfer_done = false;
    uint8_t tx_data[10];
    tx_data[0] = 0x03; // Register Address
    memcpy(&tx_data[1], icm20948_default_registers, 9);
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);
    NRF_LOG_INFO("[ICM20948] Default Registers Written.");
}

void icm20948_read_all_registers(ble_imu_t *p_imu) {
    m_xfer_done = false;
    uint8_t tx_data[1] = {ADDR_ICM20948_ACCEL_XOUT_H}; // START ADDRESS
    uint8_t rx_data[12];
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);
    m_xfer_done = false;
    err_code = nrf_drv_twi_rx(&m_twi, ICM20948_I2C_ADDRESS, rx_data, sizeof(rx_data));
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done); 
#if ICM20948_LOG_DEBUG
    NRF_LOG_HEXDUMP_INFO(rx_data, 12);
#endif
    memcpy(&p_imu->data_buffer[p_imu->data_buffer_count], rx_data, sizeof(rx_data));
    p_imu->data_buffer_count += sizeof(rx_data);
}

void icm20948_get_data_offline(uint8_t *combined_buffer, uint16_t *buf_count) {
    m_xfer_done = false;

    uint8_t tx_data[1] = {ADDR_ICM20948_ACCEL_XOUT_H}; // START ADDRESS
    uint8_t rx_data[12];
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);
    m_xfer_done = false;
    err_code = nrf_drv_twi_rx(&m_twi, ICM20948_I2C_ADDRESS, rx_data, sizeof(rx_data));
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done); 
#if ICM20948_LOG_DEBUG
    NRF_LOG_HEXDUMP_INFO(rx_data, 12);
#endif
    memcpy(&combined_buffer[*buf_count], rx_data, 6);
    (*buf_count) += 6;   
}

void icm20948_get_data_offline_dummy(uint8_t *combined_buffer, uint16_t *buf_count) {
    m_xfer_done = false;

    uint8_t tx_data[1] = {ADDR_ICM20948_ACCEL_XOUT_H}; // START ADDRESS
    uint8_t rx_data[12];
    uint32_t err_code = nrf_drv_twi_tx(&m_twi, ICM20948_I2C_ADDRESS, tx_data, sizeof(tx_data), false);
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done);
    m_xfer_done = false;
    err_code = nrf_drv_twi_rx(&m_twi, ICM20948_I2C_ADDRESS, rx_data, sizeof(rx_data));
    APP_ERROR_CHECK(err_code);
    while (!m_xfer_done); 
#if ICM20948_LOG_DEBUG
    NRF_LOG_HEXDUMP_INFO(rx_data, 12);
#endif
    combined_buffer[*buf_count] =  0x01;
    combined_buffer[*buf_count + 1] = 0x01;
    combined_buffer[*buf_count + 2] = 0x02;
    combined_buffer[*buf_count + 3] = 0x02;
    combined_buffer[*buf_count + 4] = 0x03;
    combined_buffer[*buf_count + 5] = 0x03;
    (*buf_count) += 6;   
}