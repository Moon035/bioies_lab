#ifndef PPG_TEST_FAKE_SDK_H
#define PPG_TEST_FAKE_SDK_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>

#define NRF_SUCCESS 0u
#define NRF_ERROR_INVALID_STATE 1u
#define NRF_ERROR_TIMEOUT 2u
#define NRF_TIMER_CC_CHANNEL0 0
#define NRF_TIMER_CC_CHANNEL1 1
#define NRF_TIMER_CC_CHANNEL3 3
#define NRF_TIMER_EVENT_COMPARE3 3
#define NRF_TIMER_FREQ_1MHz 1
#define NRF_TIMER_BIT_WIDTH_32 32
#define NRF_TIMER_MODE_COUNTER 1
#define NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK 1
#define NRF_TIMER_TASK_COUNT 1
#define NRF_TIMER_TASK_STOP 2
#define NRF_DRV_SAADC_EVT_DONE 1
#define NRF_DRV_SAADC_EVT_CALIBRATEDONE 2
#define NRF_SAADC_EVENT_STOPPED 2
#define NRF_SAADC_INT_STOPPED 2
#define NRF_SAADC_TASK_STOP 2
#define NRF_SAADC_ACQTIME_10US 10
#define NRF_SAADC_EVENT_STARTED 1
#define NRF_SAADC_RESOLUTION_14BIT 14
#define NRF_SAADC_OVERSAMPLE_4X 4
#define NRF_SAADC_INPUT_AIN3 3
#define NRF_SAADC_BURST_ENABLED 1
#define APP_IRQ_PRIORITY_LOW 6
#define CRITICAL_REGION_ENTER() { ++mock_critical;
#define CRITICAL_REGION_EXIT() --mock_critical; }
#define __DMB() ((void)0)

typedef int nrf_timer_event_t;
typedef uint32_t nrf_ppi_channel_t;
typedef int16_t nrf_saadc_value_t;
typedef struct { unsigned id; } nrf_drv_timer_t;
typedef struct { int frequency, bit_width, mode; } nrf_drv_timer_config_t;
typedef struct { bool low_power_mode; int resolution, oversample, interrupt_priority; } nrf_drv_saadc_config_t;
typedef struct { int burst, acq_time; } nrf_saadc_channel_config_t;
typedef struct {
    int type;
    struct { struct { nrf_saadc_value_t *p_buffer; uint16_t size; } done; } data;
} nrf_drv_saadc_evt_t;
#define NRF_DRV_TIMER_INSTANCE(n) { n }
#define NRF_DRV_TIMER_DEFAULT_CONFIG {0, 0, 0}
#define NRF_DRV_SAADC_DEFAULT_CONFIG {false, 0, 0, 0}
#define NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(n) {0}

static unsigned mock_critical, mock_allocated, mock_aborts;
static unsigned mock_convert_calls;
static uint32_t mock_convert_error;
static bool mock_started_event = true;
static unsigned mock_wait_us;
static bool mock_stopped, mock_cal_pending, mock_cal_timeout;
static unsigned mock_stops, mock_stop_failure;
static uint32_t mock_cal_error;
static inline bool nrf_saadc_event_check(int event)
{ return event == NRF_SAADC_EVENT_STOPPED ? mock_stopped : mock_started_event; }
static inline void nrf_saadc_event_clear(int event)
{ assert(event == NRF_SAADC_EVENT_STOPPED); mock_stopped = false; }
static inline void nrf_saadc_int_disable(int mask) { assert(mask == NRF_SAADC_INT_STOPPED); }
static inline void nrf_saadc_task_trigger(int task)
{ assert(task == NRF_SAADC_TASK_STOP); ++mock_stops; mock_stopped = mock_stops != mock_stop_failure; }
static uint32_t mock_value[4], mock_cc[4][4];
static bool mock_enabled[4], mock_ppi_enabled[8];
static void (*mock_adc_handler)(nrf_drv_saadc_evt_t const *);
static nrf_saadc_value_t *mock_buffers[2];
static nrf_drv_saadc_config_t mock_adc_config;
static nrf_saadc_channel_config_t mock_channel_config;

static inline uint32_t sd_clock_hfclk_request(void) { return 0; }
static inline uint32_t sd_clock_hfclk_is_running(uint32_t *v) { *v = 1; return 0; }
static inline void nrf_delay_us(unsigned us)
{
    mock_wait_us += us;
    if (mock_cal_pending && !mock_cal_timeout) {
        assert(mock_critical == 0);
        mock_cal_pending = false;
        nrf_drv_saadc_evt_t event = {.type = NRF_DRV_SAADC_EVT_CALIBRATEDONE};
        mock_adc_handler(&event);
    }
}
static inline uint32_t nrf_drv_saadc_calibrate_offset(void)
{
    assert(mock_stops == 1 && mock_convert_calls == 0 && !mock_enabled[3]);
    for (unsigned i = 0; i < 8; ++i) assert(!mock_ppi_enabled[i]);
    if (mock_cal_error) return mock_cal_error;
    mock_cal_pending = true;
    return NRF_SUCCESS;
}
static inline uint32_t nrf_drv_timer_init(nrf_drv_timer_t const *t,
    nrf_drv_timer_config_t const *c, void (*h)(nrf_timer_event_t, void *))
{ (void)t; (void)c; (void)h; return 0; }
static inline void nrf_drv_timer_disable(nrf_drv_timer_t const *t) { mock_enabled[t->id] = false; }
static inline void nrf_drv_timer_enable(nrf_drv_timer_t const *t) { mock_enabled[t->id] = true; }
static inline void nrf_drv_timer_clear(nrf_drv_timer_t const *t) { mock_value[t->id] = 0; }
static inline uint32_t nrf_drv_timer_capture(nrf_drv_timer_t const *t, int cc)
{ mock_cc[t->id][cc] = mock_value[t->id]; return mock_value[t->id]; }
static inline uint32_t nrf_drv_timer_capture_get(nrf_drv_timer_t const *t, int cc)
{ return mock_cc[t->id][cc]; }
static inline void nrf_drv_timer_compare(nrf_drv_timer_t const *t, int cc, uint32_t v, bool irq)
{ (void)irq; mock_cc[t->id][cc] = v; }
static inline void nrf_drv_timer_extended_compare(nrf_drv_timer_t const *t, int cc,
    uint32_t v, int shorts, bool irq)
{ (void)shorts; nrf_drv_timer_compare(t, cc, v, irq); }
static inline uint32_t nrf_drv_timer_compare_event_address_get(nrf_drv_timer_t const *t, int cc)
{ return 100u + t->id * 8u + (unsigned)cc; }
static inline uint32_t nrf_drv_timer_capture_task_address_get(nrf_drv_timer_t const *t, int cc)
{ return 200u + t->id * 8u + (unsigned)cc; }
static inline uint32_t nrf_drv_timer_task_address_get(nrf_drv_timer_t const *t, int task)
{ return 300u + t->id * 8u + (unsigned)task; }
static inline uint32_t nrfx_ppi_channel_alloc(nrf_ppi_channel_t *c)
{ *c = mock_allocated++; return 0; }
static inline uint32_t nrfx_ppi_channel_assign(nrf_ppi_channel_t c, uint32_t e, uint32_t t)
{ (void)c; (void)e; (void)t; return 0; }
static inline uint32_t nrfx_ppi_channel_fork_assign(nrf_ppi_channel_t c, uint32_t t)
{ (void)c; (void)t; return 0; }
static inline uint32_t nrfx_ppi_channel_enable(nrf_ppi_channel_t c)
{ mock_ppi_enabled[c] = true; return 0; }
static inline uint32_t nrf_drv_saadc_sample_task_get(void) { return 400; }
static inline uint32_t nrf_drv_saadc_init(nrf_drv_saadc_config_t const *c,
    void (*h)(nrf_drv_saadc_evt_t const *))
{ mock_adc_config = *c; mock_adc_handler = h; return 0; }
static inline uint32_t nrf_drv_saadc_channel_init(unsigned ch, nrf_saadc_channel_config_t const *c)
{ assert(ch == 0); mock_channel_config = *c; return 0; }
static inline uint32_t nrf_drv_saadc_buffer_convert(nrf_saadc_value_t *p, uint16_t size)
{
    assert(size == 4);
    assert(mock_stops == 2 && !mock_cal_pending);
    assert(mock_channel_config.acq_time == 10);
    if (mock_convert_error) return mock_convert_error;
    if (mock_convert_calls < 2) mock_buffers[mock_convert_calls] = p;
    ++mock_convert_calls;
    return 0;
}
static inline void nrf_drv_saadc_abort(void)
{ assert(mock_critical == 0); ++mock_aborts; }
#endif
