#include "ads1292.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static test_spi_handler_t callback;
static uint8_t written[11];
static bool fail_write;
static bool fail_id;
static bool bad_readback, live_status_bits, fail_readback;
static uint8_t chip_id = ADS1292_DEVICE_ID;
static bool cs_selected, cs_released, transaction_returned;
static uint64_t elapsed_us, release_us, end_us;
static uint64_t config_written_us;
static unsigned bus_frequency;
static bool suppress_sample_completion;
static bool conversion_started, calibration_sent, fail_calibration;
static bool drdy_stuck_high, drdy_stuck_low;
static uint64_t calibration_started_us;
static unsigned calibration_commands;
unsigned nrf_gpio_pin_read(unsigned pin) {
    assert(pin == ADS1292_DRDY_PIN);
    assert(calibration_sent);
    if (drdy_stuck_low) return 0;
    if (drdy_stuck_high) return 1;
    return elapsed_us - calibration_started_us < 25000;
}
void nrf_spim_frequency_set(void *instance, unsigned frequency) {
    (void)instance;
    assert(!cs_selected);
    bus_frequency = frequency;
}
void nrf_delay_us(uint32_t n) { elapsed_us += n; }
void nrf_delay_ms(uint32_t n) { elapsed_us += (uint64_t)n * 1000; }
void nrf_gpio_pin_clear(unsigned pin) {
    if (pin != ADS1292_CS_PIN) return;
    assert(!cs_selected);
    if (cs_released) assert(elapsed_us - release_us >= 10);
    cs_selected = true;
    transaction_returned = false;
}
void nrf_gpio_pin_set(unsigned pin) {
    if (pin != ADS1292_CS_PIN || !cs_selected) return;
    if (transaction_returned) assert(elapsed_us - end_us >= 10);
    cs_selected = false;
    cs_released = true;
    release_us = elapsed_us;
}
static uint64_t test_tick = 1000;
static uint32_t test_count = 1;
static bool stamp_valid = true, stamp_crosses_edge;
static bool stamp_clock(uint64_t *tick) {
    *tick = test_tick;
    if (stamp_crosses_edge) test_count++;
    return stamp_valid;
}
static uint32_t stamp_count(void) { return test_count; }
uint32_t nrf_drv_spi_init(nrf_drv_spi_t const *spi, nrf_drv_spi_config_t const *config,
                         test_spi_handler_t handler, void *context)
{
    (void)spi; (void)config; (void)context;
    assert(config->ss_pin == NRF_DRV_SPI_PIN_NOT_USED);
    assert(config->frequency == NRF_DRV_SPI_FREQ_500K);
    assert(config->orc == 0);
    callback = handler;
    return NRF_SUCCESS;
}
void nrf_drv_spi_uninit(nrf_drv_spi_t const *spi) { (void)spi; }
uint32_t nrf_drv_spi_transfer(nrf_drv_spi_t const *spi, uint8_t const *tx,
                            uint8_t tx_size, uint8_t *rx, uint8_t rx_size)
{
    (void)spi;
    assert(cs_selected);
    assert(bus_frequency == (tx_size ? NRF_SPIM_FREQ_500K : NRF_SPIM_FREQ_1M));
    if (tx_size == 1) assert(rx == NULL && rx_size == 0);
    if (rx) memset(rx, 0, rx_size);
    if (tx_size == 13 && tx[0] == (ADS1291_2_OPC_WREG | ADS1291_2_REGADDR_CONFIG1)) {
        if (fail_write) return NRF_ERROR_BUSY;
        memcpy(written, tx + 2, sizeof(written));
        assert(tx[1] == 10);
        config_written_us = elapsed_us;
    }
    /* RREG returns register data after two opcode bytes (TI section 8.5.2.11). */
    if (tx_size >= 2 && tx[0] == ADS1291_2_OPC_RREG && rx_size >= 3) {
        if (fail_id) return NRF_ERROR_BUSY;
        if (tx[1] == 11 && fail_readback) return NRF_ERROR_BUSY;
        rx[2] = chip_id;
        for (unsigned i = 0; i < tx[1] && i < sizeof(written) && i + 3 < rx_size; ++i)
            rx[i + 3] = written[i];
        if (tx[1] == 11) {
            assert(tx_size == 14 && rx_size == 14);
            if (bad_readback) rx[2 + ADS1291_2_REGADDR_CONFIG2] ^= 1;
            if (live_status_bits) {
                rx[2 + ADS1291_2_REGADDR_LOFF_STAT] |= 0x1F;
                rx[2 + ADS1291_2_REGADDR_GPIO] |= 0x03;
            }
        }
    }
    if (tx_size == 1 && tx[0] == ADS1291_2_OPC_START) {
        assert(elapsed_us - config_written_us >= 500000);
        conversion_started = true;
    }
    if (tx_size == 1 && tx[0] == ADS1291_2_OPC_OFFSETCAL) {
        assert(conversion_started && !(written[0] & 0x80));
        assert(written[ADS1291_2_REGADDR_RESP2 - 1] == 0x87);
        ++calibration_commands;
        if (fail_calibration) return NRF_ERROR_BUSY;
        calibration_sent = true;
        calibration_started_us = elapsed_us;
    }
    if (tx_size == 1 && (tx[0] == ADS1291_2_OPC_RDATAC ||
                        tx[0] == ADS1291_2_OPC_STANDBY)) {
        assert(ads1292_diagnostics.offset_calibrated);
        assert(elapsed_us - calibration_started_us >= 25000);
        assert(written[ADS1291_2_REGADDR_RESP2 - 1] & 0x80);
    }
    transaction_returned = true;
    end_us = elapsed_us;
    if (tx_size == 0 && suppress_sample_completion) return NRF_SUCCESS;
    callback(NULL, NULL);
    assert(!cs_selected);
    return NRF_SUCCESS;
}
int main(int argc, char **argv)
{
    const char *scenario = argc > 1 ? argv[1] : "normal";
    fail_write = strcmp(scenario, "failed-transfer") == 0;
    bad_readback = strcmp(scenario, "bad-readback") == 0;
    live_status_bits = strcmp(scenario, "live-status") == 0;
    fail_readback = strcmp(scenario, "failed-readback") == 0;
    fail_calibration = strcmp(scenario, "failed-calibration") == 0;
    drdy_stuck_high = strcmp(scenario, "calibration-high") == 0;
    drdy_stuck_low = strcmp(scenario, "calibration-low") == 0;
    ads129x_info_t info = {0};
    ads1292_initialize(&info);
    if (strcmp(scenario, "async-read") == 0) {
        assert(ads1292_recording_ready(&info));
        ads1292_read_stamp_source(stamp_clock, stamp_count);
        suppress_sample_completion = true;
        uint64_t started = elapsed_us;
        assert(ads1292_read_begin() == NRF_SUCCESS);
        assert(elapsed_us - started == 1); /* CS setup only, no completion wait. */
        assert(ads1292_read_pending() && cs_selected);
        uint8_t sample[9]; uint32_t count; uint64_t tick;
        assert(!ads1292_read_take_timed(sample, &count, &tick));
        assert(ads1292_read_begin() == NRF_ERROR_BUSY);
        callback(NULL, NULL);
        assert(!cs_selected);
        assert(ads1292_read_take_timed(sample, &count, &tick));
        assert(count == test_count && tick == test_tick);
        assert(!ads1292_read_pending());
        assert(ads1292_read_begin() == NRF_SUCCESS);
        ads1292_read_cancel();
        assert(!ads1292_commands_ok() && !ads1292_read_pending() && !cs_selected);
        puts("ECG asynchronous read, deferred completion, busy guard and cancel PASS");
        return 0;
    }
    if (fail_calibration || drdy_stuck_high || drdy_stuck_low) {
        assert(calibration_commands == 1);
        assert(!ads1292_recording_ready(&info));
        assert(!ads1292_diagnostics.offset_calibrated && !ads1292_diagnostics.verified);
        if (fail_calibration) assert(!ads1292_commands_ok());
        else assert(elapsed_us - calibration_started_us >= 2000000);
    } else if (fail_write) {
        assert(!ads1292_commands_ok());
        assert(info.nChs == 0 && info.CH2SET == 0);
        assert(!ads1292_recording_ready(&info));
    } else if (bad_readback || fail_readback) {
        assert(!ads1292_recording_ready(&info));
        assert(!ads1292_diagnostics.verified);
        if (bad_readback) {
            assert(ads1292_commands_ok());
            assert(ads1292_diagnostics.mismatch_mask == (1u << ADS1291_2_REGADDR_CONFIG2));
            assert(info.CONFIG2 == (written[1] ^ 1));
        } else assert(!ads1292_commands_ok());
    } else {
        assert(ads1292_commands_ok() && info.nChs == 2);
        assert(ads1292_diagnostics.verified && ads1292_diagnostics.mismatch_mask == 0);
        assert(ads1292_diagnostics.mode == ADS1292_DIAGNOSTIC_MODE);
        assert(ads1292_diagnostics.offset_calibrated && calibration_commands == 1);
        assert(written[0] == 0x02 && written[2] == 0x10 && written[4] == 0x81);
        assert(written[1] == (ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_TEST ? 0xA3 : 0xA0));
        assert(written[3] == (ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_SHORT ? 0x11 :
            ADS1292_DIAGNOSTIC_MODE == ADS1292_INPUT_TEST ? 0x15 : 0x10));
        assert(info.CONFIG1 == written[0]);
        assert(info.CONFIG2 == written[1]);
        assert(info.CH1SET == written[3]);
        assert(info.CH2SET == written[4]);
        assert(info.RLD_SENS == written[5]);
        /* This is the START condition that previously reset/stopped the MCU. */
        assert(!(info.CH1SET & 0x80) && (info.CH2SET & 0x80));
        assert(ads1292_recording_ready(&info));
        const uint8_t ids[] = {ADS1291_DEVICE_ID, ADS1292_DEVICE_ID,
                               ADS1292R_DEVICE_ID, 0x00, 0xFF};
        for (unsigned i = 0; i < sizeof(ids); ++i) {
            chip_id = ids[i];
            info.nChs = 2;
            ads1292_check_id(&info);
            assert(info.nChs == (i == 0 ? 1 : i < 3 ? 2 : 0));
            assert(ads1292_recording_ready(&info) == (i < 3));
        }
        chip_id = ADS1292_DEVICE_ID;
        ads1292_check_id(&info);
        info.CH2SET = 0;
        assert(!ads1292_recording_ready(&info));
        info.CH2SET = written[4];
        info.nChs = 0;
        assert(!ads1292_recording_ready(&info));
        assert(!ads1292_recording_ready(NULL));
        info.nChs = 2;
        info.CONFIG1 ^= 1;
        assert(!ads1292_recording_ready(&info));
        info.CONFIG1 = written[0];
        ads1292_read_stamp_source(stamp_clock,stamp_count);
        assert(ads1292_read_begin() == NRF_SUCCESS);
        test_tick += 10000; test_count++;
        uint8_t sample[9]; uint32_t completed_count; uint64_t completed_tick;
        assert(ads1292_read_take_timed(sample,&completed_count,&completed_tick));
        assert(completed_tick == 1000 && completed_count == 1);
        assert(!ads1292_read_take_timed(sample,&completed_count,&completed_tick));
        stamp_valid = false;
        assert(ads1292_read_begin() == NRF_SUCCESS);
        assert(ads1292_read_take_timed(sample,&completed_count,&completed_tick));
        assert(completed_tick == UINT64_MAX && completed_count == UINT32_MAX);
        stamp_valid = true; stamp_crosses_edge = true;
        assert(ads1292_read_begin() == NRF_SUCCESS);
        assert(ads1292_read_take_timed(sample,&completed_count,&completed_tick));
        assert(completed_tick == UINT64_MAX && completed_count == UINT32_MAX);
        fail_id = true;
        info.nChs = 2;
        ads1292_check_id(&info);
        assert(info.nChs == 0 && !ads1292_commands_ok());
        assert(!ads1292_recording_ready(&info));
    }
    printf("ECG driver startup PASS (mode=%d, %s)\n", ADS1292_DIAGNOSTIC_MODE, scenario);
    return 0;
}
