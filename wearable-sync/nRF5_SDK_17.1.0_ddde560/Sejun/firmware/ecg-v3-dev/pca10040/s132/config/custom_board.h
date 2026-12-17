#ifndef CUSTOM_BOARD_H
#define CUSTOM_BOARD_H

#define BUTTONS_NUMBER 0
#define BUTTONS_ACTIVE_STATE 1

/* PPG-compatible power indicator pins, active-low. */
#define ECG_STATUS_LED_ENABLED 1
#define ECG_STATUS_LED_BLUE_PIN 9
#define ECG_STATUS_LED_GREEN_PIN 10

#if !defined(ASTHMA_DEVICE_V0_1_1)
#include "uicr_config.h" 
// needed to set NFC pins (P0.09 and P0.10) as gpio - these are not used on V0.1.0
#error "CUSTOM_BOARD.H - DEVICE NOT DEFINED!" // Other devices are not yet implemented. 
#endif

#if defined(ASTHMA_DEVICE_V0_1_1)
#define NAND_FLASH_ENABLED 0
#define IMU_ENABLED 0
#endif

enum recording_mode_t 
{
    RECORDING_MODE1,
    RECORDING_MODE2,
    RECORDING_MODE_DISABLED
};

#endif // CUSTOM_BOARD_H
