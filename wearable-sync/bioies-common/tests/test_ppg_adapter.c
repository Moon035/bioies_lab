#include "fake_sdk.h"
#ifdef PPG_TEST_DIAGNOSTIC
#include "../../nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ppg-adc12-diagnostic/ppg_acquisition.c"
#else
#include "../../nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ppg-v3-dev/ppg_acquisition.c"
#endif
#include <stdio.h>
#include <stdlib.h>

/* Register/driver-call model only, not a PPI or EasyDMA timing simulator. */
static void completion(unsigned slot, uint32_t count)
{
    mock_value[2] = count;
    mock_value[1] = count * 10000u + 100u;
    mock_cc[1][1] = count * 10000u;
    for (unsigned i = 0; i < 4; ++i) mock_buffers[slot][i] = (int16_t)(count - 4u + i);
    nrf_drv_saadc_evt_t event = {.type = NRF_DRV_SAADC_EVT_DONE};
    event.data.done.p_buffer = mock_buffers[slot];
    event.data.done.size = 4;
    mock_adc_handler(&event);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    int scenario = atoi(argv[1]);
    if (scenario >= 7) {
        if (scenario == 7) mock_cal_error = 99;
        if (scenario == 8) mock_cal_timeout = true;
        if (scenario == 9) mock_stop_failure = 1;
        if (scenario == 10) mock_stop_failure = 2;
        assert(ppg_acquisition_init() == (scenario == 7 ? 99u : NRF_ERROR_TIMEOUT));
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
        assert(ppg_acquisition_start() == NRF_ERROR_INVALID_STATE);
        assert(mock_convert_calls == 0 && !mock_enabled[3]);
        for (unsigned i = 0; i < 8; ++i) assert(!mock_ppi_enabled[i]);
        printf("PPG calibration failure scenario %d: PASS\n", scenario);
        return 0;
    }
    assert(ppg_acquisition_init() == NRF_SUCCESS);
    unsigned startup_wait = mock_wait_us;
    assert(calibration_done && mock_stops == 2);
    assert(mock_adc_config.resolution == 14 && mock_adc_config.oversample == 4);
    assert(!mock_adc_config.low_power_mode && mock_channel_config.burst == 1);
    assert(mock_allocated == 3);
    assert(ppg_acquisition_status().settled);
    assert(ppg_acquisition_start() == NRF_SUCCESS);
    assert(mock_enabled[3] && mock_convert_calls == 2);
    assert(!ppg_acquisition_status().settled);
    assert(ppg_acquisition_start() == NRF_ERROR_INVALID_STATE);
    ppg_acquisition_block_t block;

    if (scenario == 0) {
        completion(0, 4);
        assert(ppg_acquisition_take(&block));
        assert(block.first_index == 0 && block.first_tick_us == 10000);
        for (int i = 0; i < 4; ++i) assert(block.values[i] == i);
        assert(mock_convert_calls == 3);
        assert(ppg_acquisition_request_stop());
        assert(mock_cc[2][1] == 12 && mock_ppi_enabled[2]);
        completion(1, 8);
        assert(ppg_acquisition_take(&block));
        assert(block.first_index == 4);
        completion(0, 12);
        assert(!mock_enabled[3]);
        unsigned calls = mock_convert_calls;
        assert(ppg_acquisition_take(&block));
        assert(mock_convert_calls == calls);
        ppg_acquisition_poll();
        ppg_acquisition_status_t s = ppg_acquisition_status();
        assert(s.state == PPG_ACQ_STOPPED && s.settled);
        assert(s.accepted_samples == 12 && s.copied_samples == 12);
        assert(s.unaccounted_triggers == 0 && mock_aborts == 1);
        assert(s.stop_requested_tick_us == 40100 && s.last_sample_tick_us == 120000);
        ppg_acquisition_poll();
        assert(mock_aborts == 1);
    } else if (scenario == 1) {
        completion(0, 4);
        completion(1, 8);
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
        assert(!mock_enabled[3]);
        assert(ppg_acquisition_take(&block) && block.first_index == 0);
        assert(ppg_acquisition_take(&block) && block.first_index == 4);
        ppg_acquisition_poll();
        assert(ppg_acquisition_status().copied_samples == 8);
    } else if (scenario == 2) {
        completion(0, 5);
        ppg_acquisition_poll();
        ppg_acquisition_status_t s = ppg_acquisition_status();
        assert(s.state == PPG_ACQ_FAULT && s.accepted_samples == 0);
        assert(s.unaccounted_triggers == 5 && s.settled);
    } else if (scenario == 3) {
        completion(0, 4);
        mock_convert_error = 99;
        assert(ppg_acquisition_take(&block));
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
        assert(!mock_enabled[3] && block.values[3] == 3);
        ppg_acquisition_poll();
    } else if (scenario == 4) {
        mock_value[1] = 80001;
        ppg_acquisition_poll();
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
        assert(!mock_enabled[3] && mock_aborts == 1);
    } else if (scenario == 6) {
        completion(0, 4);
        mock_started_event = false;
        assert(ppg_acquisition_take(&block));
        assert(mock_wait_us == startup_wait + 1000);
        assert(mock_convert_calls == 2);
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
    } else {
        mock_value[2] = 2;
        ppg_acquisition_abort();
        ppg_acquisition_poll();
        assert(ppg_acquisition_status().unaccounted_triggers == 2);
        assert(ppg_acquisition_status().state == PPG_ACQ_FAULT);
    }
    assert(mock_critical == 0);
    printf("PPG adapter scenario %d: PASS\n", scenario);
    return 0;
}
