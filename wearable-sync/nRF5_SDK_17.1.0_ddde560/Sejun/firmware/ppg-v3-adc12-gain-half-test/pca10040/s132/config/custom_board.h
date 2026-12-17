#ifndef CUSTOM_BOARD_H
#define CUSTOM_BOARD_H

#define BUTTONS_NUMBER 0
#define BUTTONS_ACTIVE_STATE 1

#if !defined(YKL_BOARD)
// needed to set NFC pins (P0.09 and P0.10) as gpio - these are not used on V0.1.0
#error "CUSTOM_BOARD.H - DEVICE NOT DEFINED!" // Other devices are not yet implemented. 
#endif

#if defined(YKL_BOARD)
  #define SFH_7070
  //#define DUMMY_PPG
  #define LED_1 9 // Blue
  #define LED_2 10 // Green
#endif

#if defined(ASTHMA_DEVICE_V0_1_1)
#define NAND_FLASH_ENABLED 0
#endif

// Define peripherals present on each device:
#if defined(ISP1507_ADS1298_BREAKOUT_BOARD)
#define ADS1298
#endif

#if defined(AWSEL_ADS1298_GEN2_BOARD)
#define ADS1298
//#define ICM42688P
#define DUMMY_IMU
#endif

#if defined(JIIM_ADS1298_GEN1)
#define ADS1298
#define ICM42688P
#endif

#if defined(AWSEL_ADS1298_ECG) 
#define ADS1298
#define MAX16150_CLR_PIN 13
//#define DUMMY_IMU
#endif

enum recording_mode_t 
{
    RECORDING_MODE1,
    RECORDING_MODE2,
    RECORDING_MODE3,
    RECORDING_MODE_DISABLED
};

#endif // CUSTOM_BOARD_H