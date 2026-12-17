#ifndef ECG_TEST_SPI_H
#define ECG_TEST_SPI_H
#include <stdint.h>
#include <stddef.h>
#define NRF_SUCCESS 0u
#define NRF_ERROR_INVALID_STATE 8u
#define NRF_ERROR_BUSY 17u
#define NRF_DRV_SPI_INSTANCE(n) {n}
#define NRF_DRV_SPI_BIT_ORDER_MSB_FIRST 0
#define NRF_DRV_SPI_FREQ_1M 1000000
#define NRF_DRV_SPI_FREQ_500K 500000
#define NRF_SPIM_FREQ_500K 500000
#define NRF_SPIM_FREQ_1M 1000000
#define NRF_SPIM0 ((void *)0)
void nrf_spim_frequency_set(void *instance, unsigned frequency);
#define NRF_DRV_SPI_PIN_NOT_USED 255
#define NRF_DRV_SPI_MODE_1 1
#define APP_IRQ_PRIORITY_HIGHEST 2
typedef struct { unsigned instance; } nrf_drv_spi_t;
typedef struct { unsigned unused; } nrf_drv_spi_evt_t;
typedef struct {
    unsigned bit_order, ss_pin, miso_pin, mosi_pin, sck_pin;
    unsigned frequency, irq_priority, mode, orc;
} nrf_drv_spi_config_t;
typedef void (*test_spi_handler_t)(nrf_drv_spi_evt_t const *, void *);
uint32_t nrf_drv_spi_init(nrf_drv_spi_t const *, nrf_drv_spi_config_t const *, test_spi_handler_t, void *);
void nrf_drv_spi_uninit(nrf_drv_spi_t const *);
uint32_t nrf_drv_spi_transfer(nrf_drv_spi_t const *, uint8_t const *, uint8_t, uint8_t *, uint8_t);
#endif
