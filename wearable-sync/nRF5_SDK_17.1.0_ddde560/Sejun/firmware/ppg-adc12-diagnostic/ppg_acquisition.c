#include "ppg_acquisition.h"
#include "../../../../bioies-common/firmware/nrf/ppg_saadc_calibration.h"
#include "../../../../bioies-common/firmware/device_clock.h"
#include "../../../../bioies-common/firmware/ppg_dma_guard.h"
#include "../../../../bioies-common/firmware/ppg_stop_plan.h"
#include "app_util_platform.h"
#include "nrf_drv_saadc.h"
#include "nrf_drv_timer.h"
#include "nrf_delay.h"
#include "nrf_soc.h"
#include "nrfx_ppi.h"
#include <string.h>

/* TIMER1: epoch/capture; TIMER2: trigger count; TIMER3: 100 Hz. */
static const nrf_drv_timer_t clock_timer = NRF_DRV_TIMER_INSTANCE(1);
static const nrf_drv_timer_t counter = NRF_DRV_TIMER_INSTANCE(2);
static const nrf_drv_timer_t sampler = NRF_DRV_TIMER_INSTANCE(3);
static nrf_ppi_channel_t sample_ppi, capture_ppi, stop_ppi;
static nrf_saadc_value_t buffers[2][PPG_DMA_SAMPLES];
static device_clock_t clock_state;
static ppg_dma_guard_t guard;
static volatile ppg_acquisition_state_t state;
static bool init_attempted, started, settled;
static volatile bool calibration_done;
static uint32_t stop_target;
static uint64_t progress_tick, stop_deadline, stop_requested_tick;

/* Prevent the SDK's unbounded STARTED wait; caller excludes SAADC IRQs. */
static uint32_t queue_secondary(nrf_saadc_value_t *buffer)
{
    for (unsigned remaining = 1000; remaining; --remaining) {
        if (nrf_saadc_event_check(NRF_SAADC_EVENT_STARTED))
            return nrf_drv_saadc_buffer_convert(buffer, PPG_DMA_SAMPLES);
        nrf_delay_us(1);
    }
    return NRF_ERROR_TIMEOUT;
}

static uint32_t trigger_count(void)
{
    return nrf_drv_timer_capture(&counter, NRF_TIMER_CC_CHANNEL0);
}

/* Call under the adapter critical section. */
static bool clock_now(uint64_t *now)
{
    uint32_t raw = nrf_drv_timer_capture(&clock_timer, NRF_TIMER_CC_CHANNEL0);
    if (!device_clock_observe(&clock_state, raw)) return false;
    *now = clock_state.now_us;
    return true;
}

static void fault(void)
{
    nrf_drv_timer_disable(&sampler);
    state = PPG_ACQ_FAULT;
}

static void unused_handler(nrf_timer_event_t event, void *context)
{
    (void)event;
    (void)context;
}

static void clock_handler(nrf_timer_event_t event, void *context)
{
    (void)context;
    if (event != NRF_TIMER_EVENT_COMPARE3) return;
    CRITICAL_REGION_ENTER();
    uint64_t now;
    if (clock_now(&now)) {
        uint32_t interval = (state == PPG_ACQ_RUNNING || state == PPG_ACQ_STOPPING)
                            ? 1000u : 1000000u;
        nrf_drv_timer_compare(&clock_timer, NRF_TIMER_CC_CHANNEL3,
                             (uint32_t)now + interval, true);
    } else if (started) {
        fault();
    }
    CRITICAL_REGION_EXIT();
}

static void adc_done(nrf_drv_saadc_evt_t const *event)
{
    if (event->type == NRF_DRV_SAADC_EVT_CALIBRATEDONE) {
        calibration_done = true;
        return;
    }
    if (event->type != NRF_DRV_SAADC_EVT_DONE) return;
    CRITICAL_REGION_ENTER();
    if (state == PPG_ACQ_RUNNING || state == PPG_ACQ_STOPPING) {
        uint8_t slot = event->data.done.p_buffer == buffers[0] ? 0u :
                       event->data.done.p_buffer == buffers[1] ? 1u : 2u;
        uint32_t before = trigger_count();
        uint32_t captured = nrf_drv_timer_capture_get(&clock_timer, NRF_TIMER_CC_CHANNEL1);
        uint64_t now, tick;
        bool valid = clock_now(&now);
        uint32_t after = trigger_count();
        valid = valid && before == after &&
                device_clock_resolve(&clock_state, captured, &tick);
        if (!valid || !ppg_dma_guard_done(&guard, slot, event->data.done.size, after, tick)) {
            fault();
        } else {
            progress_tick = now;
            if (state == PPG_ACQ_STOPPING) {
                int position = ppg_stop_position(after, stop_target);
                if (position > 0) fault();
                else if (position == 0) {
                    nrf_drv_timer_disable(&sampler);
                    state = ppg_dma_guard_stop(&guard, after) ? PPG_ACQ_STOPPED : PPG_ACQ_FAULT;
                }
            }
        }
    }
    CRITICAL_REGION_EXIT();
}

uint32_t ppg_acquisition_init(void)
{
    if (init_attempted) return NRF_ERROR_INVALID_STATE;
    init_attempted = true;
    /* Startup failures require reset; resources are not reused after failure. */
    uint32_t result = sd_clock_hfclk_request();
    if (result != NRF_SUCCESS) return result;
    uint32_t running = 0;
    for (unsigned i = 0; i < 1000; ++i) {
        result = sd_clock_hfclk_is_running(&running);
        if (result != NRF_SUCCESS || running) break;
        nrf_delay_us(100);
    }
    if (result != NRF_SUCCESS) return result;
    if (!running) return NRF_ERROR_TIMEOUT;

    nrf_drv_timer_config_t config = NRF_DRV_TIMER_DEFAULT_CONFIG;
    config.frequency = NRF_TIMER_FREQ_1MHz;
    config.bit_width = NRF_TIMER_BIT_WIDTH_32;
    result = nrf_drv_timer_init(&clock_timer, &config, clock_handler);
    if (result != NRF_SUCCESS) return result;
    result = nrf_drv_timer_init(&sampler, &config, unused_handler);
    if (result != NRF_SUCCESS) return result;
    config.mode = NRF_TIMER_MODE_COUNTER;
    result = nrf_drv_timer_init(&counter, &config, unused_handler);
    if (result != NRF_SUCCESS) return result;
    device_clock_init(&clock_state);
    (void)device_clock_observe(&clock_state, 0);
    nrf_drv_timer_clear(&clock_timer);
    nrf_drv_timer_compare(&clock_timer, NRF_TIMER_CC_CHANNEL3, 1000000u, true);
    nrf_drv_timer_enable(&clock_timer);
    nrf_drv_timer_extended_compare(&sampler, NRF_TIMER_CC_CHANNEL0, PPG_DMA_PERIOD_US,
                                  NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK, false);
    nrf_drv_timer_clear(&counter);
    nrf_drv_timer_enable(&counter);

    result = nrfx_ppi_channel_alloc(&sample_ppi);
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_alloc(&capture_ppi);
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_alloc(&stop_ppi);
    if (result != NRF_SUCCESS) return result;
    uint32_t event = nrf_drv_timer_compare_event_address_get(&sampler, NRF_TIMER_CC_CHANNEL0);
    result = nrfx_ppi_channel_assign(sample_ppi, event, nrf_drv_saadc_sample_task_get());
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_fork_assign(sample_ppi,
        nrf_drv_timer_task_address_get(&counter, NRF_TIMER_TASK_COUNT));
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_assign(capture_ppi, event,
        nrf_drv_timer_capture_task_address_get(&clock_timer, NRF_TIMER_CC_CHANNEL1));
    if (result != NRF_SUCCESS) return result;
    result = nrfx_ppi_channel_assign(stop_ppi,
        nrf_drv_timer_compare_event_address_get(&counter, NRF_TIMER_CC_CHANNEL1),
        nrf_drv_timer_task_address_get(&sampler, NRF_TIMER_TASK_STOP));
    if (result != NRF_SUCCESS) return result;

    nrf_drv_saadc_config_t adc = NRF_DRV_SAADC_DEFAULT_CONFIG;
    adc.low_power_mode = false;
    /* Restore four-conversion averaging at the unchanged 100 Hz trigger. */
    adc.resolution = NRF_SAADC_RESOLUTION_14BIT;
    adc.oversample = NRF_SAADC_OVERSAMPLE_4X;
    adc.interrupt_priority = APP_IRQ_PRIORITY_LOW;
    result = nrf_drv_saadc_init(&adc, adc_done);
    if (result != NRF_SUCCESS) return result;
    nrf_saadc_channel_config_t channel =
        NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(NRF_SAADC_INPUT_AIN3);
    channel.burst = NRF_SAADC_BURST_ENABLED;
    channel.acq_time = NRF_SAADC_ACQTIME_10US;
    result = nrf_drv_saadc_channel_init(0, &channel);
    if (result != NRF_SUCCESS) return result;
    result = ppg_saadc_calibrate_startup(&calibration_done);
    if (result != NRF_SUCCESS) {
        state = PPG_ACQ_FAULT;
        return result;
    }
    state = PPG_ACQ_READY;
    return NRF_SUCCESS;
}

uint32_t ppg_acquisition_start(void)
{
    if (state != PPG_ACQ_READY || started) return NRF_ERROR_INVALID_STATE;
    started = true;
    uint32_t result = nrf_drv_saadc_buffer_convert(buffers[0], PPG_DMA_SAMPLES);
    if (result == NRF_SUCCESS) {
        CRITICAL_REGION_ENTER();
        result = queue_secondary(buffers[1]);
        CRITICAL_REGION_EXIT();
    }
    if (result != NRF_SUCCESS) { fault(); return result; }
    CRITICAL_REGION_ENTER();
    (void)ppg_dma_guard_init(&guard, trigger_count());
    if (!clock_now(&progress_tick)) result = NRF_ERROR_INVALID_STATE;
    if (result == NRF_SUCCESS) result = nrfx_ppi_channel_enable(capture_ppi);
    if (result == NRF_SUCCESS) result = nrfx_ppi_channel_enable(sample_ppi);
    if (result == NRF_SUCCESS) {
        state = PPG_ACQ_RUNNING;
        nrf_drv_timer_compare(&clock_timer, NRF_TIMER_CC_CHANNEL3,
                             (uint32_t)progress_tick + 1000u, true);
        nrf_drv_timer_clear(&sampler);
        nrf_drv_timer_enable(&sampler);
    } else fault();
    CRITICAL_REGION_EXIT();
    return result;
}

bool ppg_acquisition_request_stop(void)
{
    bool result = false;
    CRITICAL_REGION_ENTER();
    if (state == PPG_ACQ_STOPPING || state == PPG_ACQ_STOPPED) result = true;
    else if (state == PPG_ACQ_RUNNING) {
        uint64_t now;
        stop_target = ppg_stop_target(trigger_count());
        nrf_drv_timer_compare(&counter, NRF_TIMER_CC_CHANNEL1, stop_target, false);
        if (!clock_now(&now) || nrfx_ppi_channel_enable(stop_ppi) != NRF_SUCCESS ||
            ppg_stop_position(trigger_count(), stop_target) >= 0) fault();
        else {
            stop_requested_tick = now;
            stop_deadline = now + 100000u;
            state = PPG_ACQ_STOPPING;
            result = true;
        }
    }
    CRITICAL_REGION_EXIT();
    return result;
}

void ppg_acquisition_poll(void)
{
    if (!started || settled) return;
    bool finish;
    CRITICAL_REGION_ENTER();
    uint64_t now;
    if (state == PPG_ACQ_RUNNING || state == PPG_ACQ_STOPPING) {
        if (!clock_now(&now) || now - progress_tick > 80000u ||
            (state == PPG_ACQ_STOPPING && now > stop_deadline)) fault();
    }
    finish = state == PPG_ACQ_STOPPED || state == PPG_ACQ_FAULT;
    CRITICAL_REGION_EXIT();
    if (finish) {
        /* Abort waits for an IRQ, so never call it in a critical section. */
        nrf_drv_saadc_abort();
        CRITICAL_REGION_ENTER();
        if (!ppg_dma_guard_stop(&guard, trigger_count())) state = PPG_ACQ_FAULT;
        settled = true;
        CRITICAL_REGION_EXIT();
    }
}

bool ppg_acquisition_take(ppg_acquisition_block_t *block)
{
    if (block == NULL || !started) return false;
    bool result = false;
    CRITICAL_REGION_ENTER();
    ppg_dma_lease_t lease;
    if (ppg_dma_guard_take(&guard, &lease)) {
        __DMB();
        memcpy(block->values, buffers[lease.slot], sizeof(block->values));
        /* Native 14-bit results already match the app's voltage scale. */
        block->first_index = lease.first_index;
        block->first_tick_us = lease.first_tick_us;
        result = ppg_dma_guard_release(&guard, &lease);
        if (result && (state == PPG_ACQ_RUNNING || state == PPG_ACQ_STOPPING)) {
            uint32_t error = queue_secondary(buffers[lease.slot]);
            if (error != NRF_SUCCESS || !ppg_dma_guard_rearm(&guard, lease.slot)) fault();
        }
        if (!result) fault();
    }
    CRITICAL_REGION_EXIT();
    return result;
}

ppg_acquisition_status_t ppg_acquisition_status(void)
{
    ppg_acquisition_status_t result;
    CRITICAL_REGION_ENTER();
    result.state = state;
    result.accepted_samples = guard.accepted_samples;
    result.copied_samples = guard.copied_samples;
    result.unaccounted_triggers = guard.unaccounted_triggers;
    result.stop_requested_tick_us = stop_requested_tick;
    result.last_sample_tick_us = guard.last_tick_us;
    /* A rejected START before DMA was armed is already quiescent. */
    result.settled = settled || !started;
    CRITICAL_REGION_EXIT();
    return result;
}

void ppg_acquisition_abort(void)
{
    if (!started) return;
    CRITICAL_REGION_ENTER();
    fault();
    CRITICAL_REGION_EXIT();
}

bool ppg_acquisition_clock(uint64_t *tick_us)
{
    if (tick_us == NULL || state == PPG_ACQ_UNINITIALIZED) return false;
    bool valid;
    CRITICAL_REGION_ENTER();
    valid = clock_now(tick_us);
    CRITICAL_REGION_EXIT();
    return valid;
}
