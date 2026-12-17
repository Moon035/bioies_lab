#include "device_clock_nrf.h"
#include "../../../../bioies-common/firmware/device_clock.h"
#include "nrf_drv_timer.h"
#include "app_util_platform.h"
#include "nrf_soc.h"
#include "nrf_delay.h"
#include "nrfx_ppi.h"

/* CC0: now; CC1: acquisition capture; CC2: read watchdog; CC3: epoch. */
static const nrf_drv_timer_t timer = NRF_DRV_TIMER_INSTANCE(1);
static device_clock_t clock_state;
static bool initialized;
static const nrf_drv_timer_t event_counter = NRF_DRV_TIMER_INSTANCE(2);
static nrf_ppi_channel_t capture_channel;
static bool capture_initialized;

static void counter_handler(nrf_timer_event_t event, void *context)
{
    (void)event;
    (void)context;
}

uint32_t bio_capture_init(uint32_t event_address)
{
    if (!initialized || capture_initialized) return NRF_ERROR_INVALID_STATE;
    nrf_drv_timer_config_t config = NRF_DRV_TIMER_DEFAULT_CONFIG;
    config.mode = NRF_TIMER_MODE_COUNTER;
    config.bit_width = NRF_TIMER_BIT_WIDTH_32;
    uint32_t result = nrf_drv_timer_init(&event_counter, &config, counter_handler);
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_alloc(&capture_channel);
    if (result != NRF_SUCCESS) {
        nrf_drv_timer_uninit(&event_counter);
        return result;
    }
    result = nrfx_ppi_channel_assign(capture_channel, event_address,
        nrf_drv_timer_capture_task_address_get(&timer, NRF_TIMER_CC_CHANNEL1));
    if (result == NRF_SUCCESS) {
        result = nrfx_ppi_channel_fork_assign(capture_channel,
            nrf_drv_timer_task_address_get(&event_counter, NRF_TIMER_TASK_COUNT));
    }
    if (result != NRF_SUCCESS) {
        (void)nrfx_ppi_channel_free(capture_channel);
        nrf_drv_timer_uninit(&event_counter);
        return result;
    }
    nrf_drv_timer_clear(&event_counter);
    nrf_drv_timer_enable(&event_counter);
    capture_initialized = true;
    return NRF_SUCCESS;
}

uint32_t bio_capture_enable(bool enabled)
{
    if (!capture_initialized) return NRF_ERROR_INVALID_STATE;
    return enabled ? nrfx_ppi_channel_enable(capture_channel)
                   : nrfx_ppi_channel_disable(capture_channel);
}

uint32_t bio_capture_count(void)
{
    return nrf_drv_timer_capture(&event_counter, NRF_TIMER_CC_CHANNEL0);
}

bool bio_capture_snapshot(uint32_t *count, uint64_t *tick_us)
{
    if (!capture_initialized || count == NULL || tick_us == NULL) return false;
    bool valid;
    CRITICAL_REGION_ENTER();
    uint32_t before = bio_capture_count();
    uint32_t capture = nrf_drv_timer_capture_get(&timer, NRF_TIMER_CC_CHANNEL1);
    uint32_t now = nrf_drv_timer_capture(&timer, NRF_TIMER_CC_CHANNEL0);
    uint32_t after = bio_capture_count();
    valid = before == after && device_clock_observe(&clock_state, now) &&
            device_clock_resolve(&clock_state, capture, tick_us);
    if (valid) *count = before;
    CRITICAL_REGION_EXIT();
    return valid;
}

void bio_clock_service_wake(bool enabled)
{
    CRITICAL_REGION_ENTER();
    if (enabled) {
        uint32_t now = nrf_drv_timer_capture(&timer, NRF_TIMER_CC_CHANNEL0);
        nrf_drv_timer_compare(&timer, NRF_TIMER_CC_CHANNEL2, now + 1000u, true);
    } else {
        nrf_timer_int_disable(timer.p_reg, NRF_TIMER_INT_COMPARE2_MASK);
    }
    CRITICAL_REGION_EXIT();
}

bool bio_clock_now(uint64_t *tick_us)
{
    bool valid = false;
    if (!initialized || tick_us == NULL) {
        return false;
    }
    CRITICAL_REGION_ENTER();
    uint32_t now = nrf_drv_timer_capture(&timer, NRF_TIMER_CC_CHANNEL0);
    valid = device_clock_observe(&clock_state, now);
    if (valid) {
        *tick_us = clock_state.now_us;
    }
    CRITICAL_REGION_EXIT();
    return valid;
}

static void timer_handler(nrf_timer_event_t event, void *context)
{
    (void)context;
    if (event == NRF_TIMER_EVENT_COMPARE2) {
        bio_clock_service_wake(true);
    }
    if (event == NRF_TIMER_EVENT_COMPARE3) {
        uint64_t now;
        if (bio_clock_now(&now)) {
            nrf_drv_timer_compare(&timer, NRF_TIMER_CC_CHANNEL3,
                                 (uint32_t)now + 1000000u, true);
        }
    }
}

uint32_t bio_clock_init(void)
{
    if (initialized) {
        return NRF_ERROR_INVALID_STATE;
    }
    /* Main-context startup only; retain crystal ownership for this boot. */
    uint32_t result = sd_clock_hfclk_request();
    if (result != NRF_SUCCESS) {
        return result;
    }
    uint32_t running = 0;
    for (unsigned attempt = 0; attempt < 1000; ++attempt) {
        result = sd_clock_hfclk_is_running(&running);
        if (result != NRF_SUCCESS || running) {
            break;
        }
        nrf_delay_us(100);
    }
    if (result != NRF_SUCCESS || !running) {
        (void)sd_clock_hfclk_release();
        return result != NRF_SUCCESS ? result : NRF_ERROR_TIMEOUT;
    }
    nrf_drv_timer_config_t config = NRF_DRV_TIMER_DEFAULT_CONFIG;
    config.frequency = NRF_TIMER_FREQ_1MHz;
    config.bit_width = NRF_TIMER_BIT_WIDTH_32;
    config.mode = NRF_TIMER_MODE_TIMER;
    result = nrf_drv_timer_init(&timer, &config, timer_handler);
    if (result != NRF_SUCCESS) {
        (void)sd_clock_hfclk_release();
        return result;
    }
    device_clock_init(&clock_state);
    (void)device_clock_observe(&clock_state, 0);
    nrf_drv_timer_clear(&timer);
    nrf_drv_timer_compare(&timer, NRF_TIMER_CC_CHANNEL3, 1000000u, true);
    initialized = true;
    nrf_drv_timer_enable(&timer);
    return NRF_SUCCESS;
}
