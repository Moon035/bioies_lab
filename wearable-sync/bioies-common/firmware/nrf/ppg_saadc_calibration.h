#ifndef BIOIES_PPG_SAADC_CALIBRATION_H
#define BIOIES_PPG_SAADC_CALIBRATION_H

#include "nrf_drv_saadc.h"
#include "nrf_delay.h"

/* Startup only: no buffers queued, sample PPI disabled, interrupts enabled. */
static uint32_t ppg_saadc_stop_before_start(void)
{
    nrf_saadc_int_disable(NRF_SAADC_INT_STOPPED);
    nrf_saadc_event_clear(NRF_SAADC_EVENT_STOPPED);
    nrf_saadc_task_trigger(NRF_SAADC_TASK_STOP);
    /* Software watchdog, not an ADC timing specification. */
    for (unsigned elapsed = 0; elapsed < 100000u; elapsed += 10u) {
        if (nrf_saadc_event_check(NRF_SAADC_EVENT_STOPPED)) {
            nrf_saadc_event_clear(NRF_SAADC_EVENT_STOPPED);
            return NRF_SUCCESS;
        }
        nrf_delay_us(10);
    }
    return NRF_ERROR_TIMEOUT;
}

static uint32_t ppg_saadc_calibrate_startup(volatile bool *done)
{
    *done = false;
    uint32_t result = ppg_saadc_stop_before_start();
    if (result != NRF_SUCCESS) return result;
    result = nrf_drv_saadc_calibrate_offset();
    if (result != NRF_SUCCESS) return result;
    for (unsigned elapsed = 0; elapsed < 1000000u && !*done; elapsed += 10u)
        nrf_delay_us(10);
    if (!*done) return NRF_ERROR_TIMEOUT;
    /* Nordic anomaly 86: stop again before the first buffer starts. */
    return ppg_saadc_stop_before_start();
}

#endif
