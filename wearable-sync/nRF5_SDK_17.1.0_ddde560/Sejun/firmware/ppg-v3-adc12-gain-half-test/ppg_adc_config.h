#ifndef PPG_ADC_CONFIG_H
#define PPG_ADC_CONFIG_H

#include "nrf_drv_saadc.h"

/* The BLE V1 profile supports the 12-bit VDD/4 settings below. */
#define PPG_ADC_RESOLUTION_BITS 12
#define PPG_ADC_RESOLUTION NRF_SAADC_RESOLUTION_12BIT
#define PPG_ADC_REFERENCE NRF_SAADC_REFERENCE_VDD4
#define PPG_ADC_GAIN_DENOMINATOR 2
#define PPG_ADC_INPUT NRF_SAADC_INPUT_AIN3
#define PPG_ADC_OVERSAMPLING NRF_SAADC_OVERSAMPLE_4X
#define PPG_ADC_ACQUISITION_TIME NRF_SAADC_ACQTIME_20US

/* A different resolution or reference needs a supported wire profile. */
_Static_assert(PPG_ADC_RESOLUTION == NRF_SAADC_RESOLUTION_12BIT &&
               PPG_ADC_RESOLUTION_BITS == 12 &&
               PPG_ADC_REFERENCE == NRF_SAADC_REFERENCE_VDD4,
               "PPG ADC hardware settings must match BLE V1");

#if PPG_ADC_GAIN_DENOMINATOR == 2
#define PPG_ADC_GAIN NRF_SAADC_GAIN1_2
#define PPG_ADC_WIRE_GAIN 3
#elif PPG_ADC_GAIN_DENOMINATOR == 4
#define PPG_ADC_GAIN NRF_SAADC_GAIN1_4
#define PPG_ADC_WIRE_GAIN 2
#else
#error "Unsupported PPG ADC gain for BLE V1"
#endif

#define PPG_ADC_WIRE_PROFILE {1, PPG_ADC_RESOLUTION_BITS, 2, PPG_ADC_WIRE_GAIN}

#endif
