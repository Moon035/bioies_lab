/* Author: Musa Mahmood
 * Date: 04/01/2023
 * License: Use this however you want.
 */

#include "ads1292.h"
#include "app_util_platform.h"
#include "nrf_delay.h"
#include "app_error.h"
#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"
#include "nrf_gpio.h"

#include "nrf_drv_gpiote.h"

#include <string.h>

volatile ads1292_diagnostics_t ads1292_diagnostics;

static uint8_t expected_config2(void)
{
    return ADS1291_2_REGDEFAULT_CONFIG2 |
        (ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_TEST ? 0x03 : 0);
}

static uint8_t expected_ch1set(void)
{
    const uint8_t mux = ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_SHORT ? 1 :
        ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_TEST ? 5 : 0;
    return (ADS1291_2_REGDEFAULT_CH1SET & 0xF0) | mux;
}

// Default registers:
uint8_t ads1291_2_default_regs[] = {
    ADS1291_2_REGDEFAULT_CONFIG1,
    ADS1291_2_REGDEFAULT_CONFIG2,
    ADS1291_2_REGDEFAULT_LOFF,
    ADS1291_2_REGDEFAULT_CH1SET,
    ADS1291_2_REGDEFAULT_CH2SET,
    ADS1291_2_REGDEFAULT_RLD_SENS,
    ADS1291_2_REGDEFAULT_LOFF_SENS,
    ADS1291_2_REGDEFAULT_LOFF_STAT,
    ADS1291_2_REGDEFAULT_RESP1,
    ADS1291_2_REGDEFAULT_RESP2,
    ADS1291_2_REGDEFAULT_GPIO
};

// SPI flags:
static volatile bool spi_xfer_done;
static uint8_t rx_data_buffer[9];
static volatile bool sample_pending;
static bool (*read_clock)(uint64_t *);
static uint32_t (*read_count)(void);
static uint64_t finished_us;
static uint32_t finished_count;
static bool finished_valid;

void ads1292_read_stamp_source(bool (*clock)(uint64_t *), uint32_t (*count)(void))
{
    read_clock = clock;
    read_count = count;
}
static bool spi_failed;
static bool spi_initialized;

static void select_adc(void)
{
    nrf_gpio_pin_clear(ADS1292_CS_PIN);
    nrf_delay_us(1);
}

static void release_adc(void)
{
    /* Allow four ADC clocks before releasing CS, then a safe high interval. */
    nrf_delay_us(10);
    nrf_gpio_pin_set(ADS1292_CS_PIN);
    nrf_delay_us(10);
}

// SPI Instance:
static const nrf_drv_spi_t spi0 = NRF_DRV_SPI_INSTANCE(0);

// SPI Event Handler:
static void spi_event_handler(nrf_drv_spi_evt_t const *p_event, void *p_context)
{
    if (sample_pending) {
        uint32_t before = read_count ? read_count() : 0;
        finished_valid = read_clock && read_count && read_clock(&finished_us);
        finished_count = read_count ? read_count() : 0;
        finished_valid = finished_valid && before == finished_count;
    }
    release_adc();
    __DMB();
    spi_xfer_done = true;
#if ADS1292_LOG_DEBUG
    NRF_LOG_DEBUG("SPI transfer completed.");
#endif
}

/* Terminal command fault: stop DMA before stack-backed buffers expire. */
static bool transfer(const uint8_t *tx, uint8_t tx_size, uint8_t *rx, uint8_t rx_size)
{
    if (spi_failed || !spi_initialized) return false;
    spi_xfer_done = false;
    /* Commands have no reply; avoid nRF52832 SPIM's one-byte RX transaction. */
    if (tx_size == 1) { rx = NULL; rx_size = 0; }
    nrf_spim_frequency_set(NRF_SPIM0, NRF_SPIM_FREQ_500K);
    select_adc();
    uint32_t error = nrf_drv_spi_transfer(&spi0, tx, tx_size, rx, rx_size);
    for (unsigned remaining = 3000; error == NRF_SUCCESS && !spi_xfer_done && remaining; --remaining)
        nrf_delay_us(1);
    if (error == NRF_SUCCESS && spi_xfer_done) return true;
    spi_failed = true;
    nrf_drv_spi_uninit(&spi0);
    release_adc();
    spi_initialized = false;
    sample_pending = false;
    NRF_LOG_ERROR("ADS1292 command transfer failed or timed out");
    return false;
}

bool ads1292_commands_ok(void) { return spi_initialized && !spi_failed; }

#define REGS_TO_UPDATE 6 // CONFIG1 to RLD_SENS inclusive:
void ads1292_update_registers(ads129x_info_t *info) {
    ads1292_diagnostics.verified = false;
    ads1292_diagnostics.offset_calibrated = false;
    NRF_LOG_INFO("Updating ADS1292 registers...");
    uint8_t tx_data[2+REGS_TO_UPDATE];
    uint8_t rx_data[2+REGS_TO_UPDATE];
    tx_data[0] = ADS1291_2_OPC_WREG | ADS1291_2_REGADDR_CONFIG1;
    tx_data[1] = REGS_TO_UPDATE - 1;
    tx_data[2] = info->CONFIG1;
    tx_data[3] = info->CONFIG2;
    tx_data[4] = ADS1291_2_REGDEFAULT_LOFF;
    tx_data[5] = info->CH1SET;
    tx_data[6] = info->CH2SET;
    tx_data[7] = info->RLD_SENS;
    NRF_LOG_INFO(">>New values: 0x[%X %X 00 %X %X %X]", info->CONFIG1,info->CONFIG2,info->CH1SET,info->CH2SET,info->RLD_SENS);
    if (!transfer(tx_data, REGS_TO_UPDATE + 2, rx_data, REGS_TO_UPDATE + 2)) return;
    NRF_LOG_INFO("Registers updated.");
}

void ads1292_init_registers(void)
{
    ads1292_diagnostics.verified = false;
    ads1292_diagnostics.offset_calibrated = false;
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Initializing ADS1292 registers...");
#endif
    const uint8_t num_registers_to_write = 11;
    uint8_t tx_data[13] = {0};
    uint8_t rx_data[13] = {0};
    // Write Register Opcode | Register Address:
    tx_data[0] = ADS1291_2_OPC_WREG | ADS1291_2_REGADDR_CONFIG1;
    tx_data[1] = num_registers_to_write - 1;
    // Copy default register values:
    memcpy(&tx_data[2], ads1291_2_default_regs, num_registers_to_write);
    tx_data[1 + ADS1291_2_REGADDR_CONFIG2] = expected_config2();
    tx_data[1 + ADS1291_2_REGADDR_CH1SET] = expected_ch1set();
    // Transaction size = 2 + number of registers to write
    if (!transfer(tx_data, num_registers_to_write + 2, rx_data, num_registers_to_write + 2)) return;
#if ADS1292_LOG_DEBUG
    NRF_LOG_INFO("Registers initialized.");
#endif
}

/* RREG is valid only after SDATAC; call before enabling conversions. */
static bool verify_registers(ads129x_info_t *info)
{
    uint8_t tx[2 + ADS1292_NUM_REGS] = {ADS1291_2_OPC_RREG, ADS1292_NUM_REGS - 1};
    uint8_t rx[sizeof(tx)] = {0};
    ads1292_diagnostics.verified = false;
    if (!transfer(tx, sizeof(tx), rx, sizeof(rx))) return false;
    ads1292_diagnostics.mismatch_mask = 0;
    for (unsigned address = 0; address < ADS1292_NUM_REGS; ++address)
        ads1292_diagnostics.registers[address] = rx[address + 2];
    for (unsigned address = 1; address < ADS1292_NUM_REGS; ++address) {
        uint8_t expected = ads1291_2_default_regs[address - 1];
        uint8_t mask = 0xFF;
        if (address == ADS1291_2_REGADDR_CONFIG2) expected = expected_config2();
        if (address == ADS1291_2_REGADDR_CH1SET) expected = expected_ch1set();
        /* Ignore live status and reserved/read-only register bits. */
        if (address == ADS1291_2_REGADDR_LOFF_STAT) mask = 0x40;
        if (address == ADS1291_2_REGADDR_GPIO) mask = 0x0C;
        if (((rx[address + 2] ^ expected) & mask) != 0)
            ads1292_diagnostics.mismatch_mask |= (uint16_t)(1u << address);
    }
    const uint8_t id = rx[2];
    if (id != ADS1291_DEVICE_ID && id != ADS1292_DEVICE_ID && id != ADS1292R_DEVICE_ID)
        ads1292_diagnostics.mismatch_mask |= 1u;
    info->nChs = id == ADS1291_DEVICE_ID ? 1 :
        (id == ADS1292_DEVICE_ID || id == ADS1292R_DEVICE_ID ? 2 : 0);
    info->CONFIG1 = rx[ADS1291_2_REGADDR_CONFIG1 + 2];
    info->CONFIG2 = rx[ADS1291_2_REGADDR_CONFIG2 + 2];
    info->CH1SET = rx[ADS1291_2_REGADDR_CH1SET + 2];
    info->CH2SET = rx[ADS1291_2_REGADDR_CH2SET + 2];
    info->RLD_SENS = rx[ADS1291_2_REGADDR_RLD_SENS + 2];
    ads1292_diagnostics.verified = ads1292_diagnostics.mismatch_mask == 0;
    return ads1292_diagnostics.verified;
}

/* Startup-only watchdog, not a datasheet calibration-duration specification. */
#define ADS1292_CALIBRATION_TIMEOUT_US 2000000u
#define ADS1292_CALIBRATION_POLL_US 10u

static bool calibrate_offset(void)
{
    ads1292_diagnostics.offset_calibrated = false;
    const uint8_t command = ADS1291_2_OPC_OFFSETCAL;
    /* TI: continuous conversion and START must precede OFFSETCAL. */
    if (!transfer(&command, 1, NULL, 0)) return false;
    bool saw_high = false;
    for (uint32_t waited = 0; waited < ADS1292_CALIBRATION_TIMEOUT_US;
         waited += ADS1292_CALIBRATION_POLL_US) {
        bool high = nrf_gpio_pin_read(ADS1292_DRDY_PIN) != 0;
        if (saw_high && !high) {
            /* A new DRDY falling edge indicates conversion has resumed. */
            ads1292_diagnostics.offset_calibrated = true;
            return true;
        }
        saw_high |= high;
        nrf_delay_us(ADS1292_CALIBRATION_POLL_US);
    }
    NRF_LOG_ERROR("ADS1292 offset calibration: no DRDY completion");
    return false;
}

void ads1292_initialize(ads129x_info_t *info)
{
    if (info == NULL) return;
    memset(info, 0, sizeof(*info));
    ads1292_diagnostics = (ads1292_diagnostics_t){.mode = ADS1292_DIAGNOSTIC_MODE};
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Initializing ADS1292...");
#endif
    // 1. Power up the ADS1292:
    ads1292_power_up();
    NRF_LOG_FLUSH();
    nrf_drv_spi_config_t spi_config;
    memset(&spi_config, 0, sizeof(spi_config));
    // 2. Initialize SPI
    spi_config.bit_order    = NRF_DRV_SPI_BIT_ORDER_MSB_FIRST;
    /* Own CS so command hold times do not depend on driver IRQ latency. */
    nrf_gpio_cfg_output(ADS1292_CS_PIN);
    nrf_gpio_pin_set(ADS1292_CS_PIN);
    spi_config.ss_pin       = NRF_DRV_SPI_PIN_NOT_USED;
    spi_config.miso_pin     = ADS1292_MISO_PIN;
    spi_config.mosi_pin     = ADS1292_MOSI_PIN;
    spi_config.sck_pin      = ADS1292_SCK_PIN;
    /* 16 us per byte exceeds the ADC's four-clock command decode time. */
    spi_config.frequency    = NRF_DRV_SPI_FREQ_500K;
    spi_config.irq_priority = APP_IRQ_PRIORITY_HIGHEST;
    spi_config.mode         = NRF_DRV_SPI_MODE_1;
    /* TI 8.5.1.5: DIN must stay low throughout sample readout. */
    spi_config.orc          = 0x00;

    APP_ERROR_CHECK(nrf_drv_spi_init(&spi0, &spi_config, spi_event_handler, NULL));
    spi_initialized = true;
    // 3. Stop Read Data Continuous Mode (rdatac):
    ads1292_stop_rdatac();
    NRF_LOG_FLUSH();
    // 4. Initialize Registers:
    ads1292_init_registers();
    NRF_LOG_FLUSH();
    if (!verify_registers(info)) {
        NRF_LOG_ERROR("ADS1292 register readback failed: %X", ads1292_diagnostics.mismatch_mask);
        return;
    }
    /* Reference and VCAP settling occurs after enabling the analog circuitry. */
    nrf_delay_ms(500);
    // 5. Soft Start:
    ads1292_soft_start_conversion();
    if (!ads1292_commands_ok() || !calibrate_offset()) {
        /* Never advertise an uncalibrated initialization as recording-ready. */
        ads1292_diagnostics.verified = false;
        ads1292_power_down();
        return;
    }
    // 6. Check ID:
    ads1292_check_id(info);
    // 7. Start Read Data Continuous Mode (rdatac):
    ads1292_start_rdatac();
    // 8. Place on Standby:
    ads1292_standby();
    NRF_LOG_FLUSH();
}

bool ads1292_recording_ready(const ads129x_info_t *info)
{
    return info != NULL && ads1292_commands_ok() && ads1292_diagnostics.verified &&
        ads1292_diagnostics.offset_calibrated && info->nChs > 0 &&
        info->CONFIG1 == ADS1291_2_REGDEFAULT_CONFIG1 &&
        info->CONFIG2 == expected_config2() && info->CH1SET == expected_ch1set() &&
        info->CH2SET == ADS1291_2_REGDEFAULT_CH2SET &&
        info->RLD_SENS == ADS1291_2_REGDEFAULT_RLD_SENS;
}

void ads1292_uninitialize(void)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Uninitializing ADS1292...");
#endif
    // Uninitialize SPI:
    nrf_drv_spi_uninit(&spi0);
    release_adc();
    spi_initialized = false;
}

void ads1292_standby(void)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Putting ADS1292 on standby...");
#endif
    uint8_t cmd = ADS1291_2_OPC_STANDBY;
    uint8_t rx_buf;
    if (!transfer(&cmd, 1, &rx_buf, 1)) return;
}

void ads1292_wakeup(void)
{
#if ADS1292_LOG_INFO
#endif
    NRF_LOG_INFO("Waking up ADS1292...");
    uint8_t cmd = ADS1291_2_OPC_WAKEUP;
    uint8_t rx_buf;
    if (!transfer(&cmd, 1, &rx_buf, 1)) return;
}

void ads1292_soft_start_conversion(void)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Starting conversion...");
#endif
    uint8_t cmd = ADS1291_2_OPC_START;
    uint8_t rx_buf;
    if (!transfer(&cmd, 1, &rx_buf, 1)) return;
}

void ads1292_stop_rdatac(void)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Stopping Read Data Continuous Mode...");
#endif
    uint8_t cmd = ADS1291_2_OPC_SDATAC;
    uint8_t rx_buf;
    if (!transfer(&cmd, 1, &rx_buf, 1)) return;
}

void ads1292_start_rdatac(void)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Starting Read Data Continuous Mode...");
#endif
    uint8_t cmd = ADS1291_2_OPC_RDATAC;
    uint8_t rx_buf;
    if (!transfer(&cmd, 1, &rx_buf, 1)) return;
}

void ads1292_power_down(void)
{
    ads1292_diagnostics.offset_calibrated = false;
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Powering down ADS1292...");
#endif
    nrf_gpio_pin_clear(ADS1292_PWDN_PIN); // Powers down the ADS1292
    nrf_delay_ms(5);
}

void ads1292_power_up(void)
{
    nrf_gpio_pin_set(ADS1292_PWDN_PIN); // Powers up the ADS1292
    nrf_delay_ms(100);
}

void ads1292_check_id(ads129x_info_t *info)
{
#if ADS1292_LOG_INFO
    NRF_LOG_INFO("Checking ID...");
#endif
    if (info == NULL) return;
    info->nChs = 0;
    /* RREG: two opcode bytes, then ID on clocks 17-24 (TI 8.5.2.11). */
    uint8_t tx_buf[3] = {ADS1291_2_OPC_RREG | ADS1291_2_REGADDR_ID, 0x00, 0x00};
    uint8_t rx_buf[3] = {0};
    if (!transfer(tx_buf, sizeof(tx_buf), rx_buf, sizeof(rx_buf))) return;
    if (rx_buf[2] == ADS1291_DEVICE_ID)
    {
        NRF_LOG_INFO("ADS1291 detected!");
        info->nChs = 1;
    }
    else if (rx_buf[2] == ADS1292_DEVICE_ID)
    {
        NRF_LOG_INFO("ADS1292 detected!");
        info->nChs = 2;
    }
    else if (rx_buf[2] == ADS1292R_DEVICE_ID)
    {
        NRF_LOG_INFO("ADS1292R detected!");
        info->nChs = 2;
    }
    else
    {
        NRF_LOG_INFO("Unknown device detected!");
        NRF_LOG_HEXDUMP_INFO(rx_buf, sizeof(rx_buf));
        info->nChs = 0;
    }
}

void ads1292_get_data_offline(uint8_t *combined_buffer, uint16_t *buf_count, bool save_ch2)
{
    if (!transfer(NULL, 0, rx_data_buffer, 9)) return;
#if ADS1292_LOG_DEBUG
    NRF_LOG_HEXDUMP_DEBUG(rx_data_buffer, 9);
#endif
    memcpy(&combined_buffer[*buf_count], &rx_data_buffer[3], 2);
    if (save_ch2)
    {
        memcpy(&combined_buffer[*buf_count + 2], &rx_data_buffer[6], 2);
        (*buf_count) += 4;
    }
    else
    {
        (*buf_count) += 2;
    }
}

void ads1292_get_data_offline_v2(uint8_t *buffer1, uint8_t *buffer2, uint16_t *buf_count1, uint16_t *buf_count2, bool save_ch2)
{
    if (!transfer(NULL, 0, rx_data_buffer, 9)) return;
#if ADS1292_LOG_DEBUG
    NRF_LOG_HEXDUMP_DEBUG(rx_data_buffer, 9);
#endif
    memcpy(&buffer1[*buf_count1], &rx_data_buffer[3], 2);
    (*buf_count1) += 2;
    if (save_ch2)
    {
        memcpy(&buffer2[*buf_count2], &rx_data_buffer[6], 2);
        (*buf_count2) += 2;
    }
}


void ads1292_get_data_offline_dummy(uint8_t *combined_buffer, uint16_t *buf_count, bool save_ch2)
{
    if (!transfer(NULL, 0, rx_data_buffer, 9)) return;
#if ADS1292_LOG_DEBUG
    NRF_LOG_HEXDUMP_DEBUG(rx_data_buffer, 9);
#endif
    combined_buffer[*buf_count] = 0x55;
    combined_buffer[*buf_count + 1] = 0x55;
    if (save_ch2) {
        combined_buffer[*buf_count + 2] = 0xAA;
        combined_buffer[*buf_count + 3] = 0xAA;
        (*buf_count) += 4;
    } else {
        (*buf_count) += 2;
    }
}

void ads1292_get_data_offline_ch2(uint8_t *combined_buffer, uint16_t *buf_count, bool save_ch2) {
    if (!transfer(NULL, 0, rx_data_buffer, 9)) return;
#if ADS1292_LOG_DEBUG
    NRF_LOG_HEXDUMP_DEBUG(rx_data_buffer, 9);
#endif
    if (save_ch2)
    {
        memcpy(&combined_buffer[*buf_count], &rx_data_buffer[6], 2);
        (*buf_count) += 2;
    }
}

void ads1292_get_data(bool get_ch1, bool get_ch2, uint8_t *ch1_buffer, uint8_t *ch2_buffer, uint16_t *buf_count) {
    // GET ALL 24-BITS:
    if (!get_ch1 && !get_ch2) return;
    if (!transfer(NULL, 0, rx_data_buffer, 9)) return;
    if (get_ch1) {
        memcpy(&ch1_buffer[*buf_count], &rx_data_buffer[3], 3);
    }
    if (get_ch2) {
        memcpy(&ch2_buffer[*buf_count], &rx_data_buffer[6], 3);
    }
    (*buf_count) += 3;
}

uint32_t ads1292_read_begin(void)
{
    if (!ads1292_commands_ok()) return NRF_ERROR_INVALID_STATE;
    if (sample_pending) {
        return NRF_ERROR_BUSY;
    }
    sample_pending = true;
    finished_valid = false;
    spi_xfer_done = false;
    /* Original sample-read speed; commands retain conservative decode timing. */
    nrf_spim_frequency_set(NRF_SPIM0, NRF_SPIM_FREQ_1M);
    select_adc();
    uint32_t result = nrf_drv_spi_transfer(&spi0, NULL, 0, rx_data_buffer, 9);
    if (result != NRF_SUCCESS) {
        release_adc();
        sample_pending = false;
        return result;
    }
    /* Return before completion; the session guard handles stalled transfers. */
    return result;
}

bool ads1292_read_pending(void)
{
    return sample_pending;
}

void ads1292_read_cancel(void)
{
    /* Terminal fault only; this development session cannot restart. */
    if (spi_initialized) nrf_drv_spi_uninit(&spi0);
    release_adc();
    spi_initialized = false;
    spi_failed = true;
    sample_pending = false;
}

bool ads1292_read_take(uint8_t sample[9])
{
    if (!sample_pending || !spi_xfer_done || sample == NULL) {
        return false;
    }
    __DMB();
    memcpy(sample, rx_data_buffer, 9);
    sample_pending = false;
    return true;
}

bool ads1292_read_take_timed(uint8_t sample[9], uint32_t *count, uint64_t *finished)
{
    if (!count || !finished || !ads1292_read_take(sample)) return false;
    /* Invalid completion evidence fails the acquisition guard. */
    *count = finished_valid ? finished_count : UINT32_MAX;
    *finished = finished_valid ? finished_us : UINT64_MAX;
    return true;
}
