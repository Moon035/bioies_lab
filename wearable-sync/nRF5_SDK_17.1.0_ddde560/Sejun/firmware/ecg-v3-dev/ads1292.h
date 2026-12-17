#ifndef ADS1292_H_
#define ADS1292_H_

#include <stdint.h>
#include <stdbool.h>
bool ads1292_commands_ok(void);
#include "nrf_drv_spi.h"

#include "custom_board.h"

// Logging flags:
#define ADS1292_LOG_INFO 0
#define ADS1292_LOG_DEBUG 0

#if defined(ASTHMA_DEVICE_V0_1_1)
// Is this same pinout as SJ device?
#define ADS1292_PWDN_PIN 16
#define ADS1292_DRDY_PIN 11
#define ADS1292_SCK_PIN 13
#define ADS1292_MOSI_PIN 14
#define ADS1292_MISO_PIN 12
#define ADS1292_CS_PIN 15
#endif

#define ADS1292_NUM_REGS 12

/**
 *  \brief ADS1291_2 register addresses.
 *
 * Consult the ADS1291/2 datasheet and user's guide for more information.
 */
#define ADS1291_2_REGADDR_ID 0x00        ///< Chip ID register. Read-only.
#define ADS1291_2_REGADDR_CONFIG1 0x01   ///< Configuration register 1. Controls conversion mode and data rate.
#define ADS1291_2_REGADDR_CONFIG2 0x02   ///< Configuration register 2. Controls LOFF comparator, reference, CLK pin, and test signal.
#define ADS1291_2_REGADDR_LOFF 0x03      ///< Lead-off control register. Controls lead-off frequency, magnitude, and threshold.
#define ADS1291_2_REGADDR_CH1SET 0x04    ///< Channel 1 settings register. Controls channel 1 input mux, gain, and power-down.
#define ADS1291_2_REGADDR_CH2SET 0x05    ///< Channel 2 settings register (ADS1292x only). Controls channel 2 input mux, gain, and power-down.
#define ADS1291_2_REGADDR_RLD_SENS 0x06  ///< RLD sense selection. Controls PGA chop frequency, RLD buffer, and channels for RLD derivation.
#define ADS1291_2_REGADDR_LOFF_SENS 0x07 ///< Lead-off sense selection. Controls current direction and selects channels that will use lead-off detection.
#define ADS1291_2_REGADDR_LOFF_STAT 0x08 ///< Lead-off status register. Bit 6 controls clock divider. For bits 4:0, 0: lead on, 1: lead off.
#define ADS1291_2_REGADDR_RESP1 0x09     ///< Respiration 1 (ADS1292R only). See datasheet.
#define ADS1291_2_REGADDR_RESP2 0x0A     ///< Respiration 2. Controls offset calibration, respiration modulator freq, and RLDREF signal source.
#define ADS1291_2_REGADDR_GPIO 0x0B      ///< GPIO register. Controls state and direction of the ADS1291_2 GPIO pins.

/**
 *  \brief ADS1291/2 SPI communication opcodes.
 *
 * Consult the ADS1291/2 datasheet and user's guide for more information.
 * For RREG and WREG opcodes, the first byte (opcode) must be ORed with the address of the register to be read/written.
 * The command is completed with a second byte 000n nnnn, where n nnnn is (# registers to read) - 1.
 */
#define ADS1291_2_OPC_WAKEUP 0x02    ///< Wake up from standby.
#define ADS1291_2_OPC_STANDBY 0x04   ///< Enter standby.
#define ADS1291_2_OPC_RESET 0x06     ///< Reset all registers.
#define ADS1291_2_OPC_START 0x08     ///< Start data conversions.
#define ADS1291_2_OPC_STOP 0x0A      ///< Stop data conversions.
#define ADS1291_2_OPC_OFFSETCAL 0x1A ///< Calibrate channel offset. RESP2.CALIB_ON must be 1. Execute after every PGA gain change.

#define ADS1291_2_OPC_RDATAC 0x10 ///< Read data continuously (registers cannot be read or written in this mode).
#define ADS1291_2_OPC_SDATAC 0x11 ///< Stop continuous data read.
#define ADS1291_2_OPC_RDATA 0x12  ///< Read single data value.

#define ADS1291_2_OPC_RREG 0x20 ///< Read register value. System must not be in RDATAC mode.
#define ADS1291_2_OPC_WREG 0x40 ///< Write register value. System must not be in RDATAC mode.

/* ID REGISTER ********************************************************************/

/**
 *  \brief Factory-programmed device ID for ADS1291/2.
 */
#define ADS1291_DEVICE_ID 0x52
#define ADS1292_DEVICE_ID 0x53
#define ADS1292R_DEVICE_ID 0x73

/* DEFAULT REGISTER VALUES ********************************************************/

#define ADS1291_2_REGDEFAULT_CONFIG1 0x02   ///< Continuous conversion at 500 SPS.
// 0x01 - 250Hz, 0x02 - 500, 0x03 1k, 0x04 2k, 0x05 4k, 0x06 8k
#define ADS1291_2_REGDEFAULT_CONFIG2 0xA0 //A0 = No test signal.
//#define ADS1291_2_REGDEFAULT_CONFIG2 0xA3   // Test signal square wave at 1Hz. 
#define ADS1291_2_REGDEFAULT_LOFF 0x10      ///< Required bit 4; 95%/5% threshold, DC lead-off at 6 nA
#define ADS1291_2_REGDEFAULT_CH1SET 0x10    ///< Channel on, gain 1, electrode input
#define ADS1291_2_REGDEFAULT_CH2SET 0x81    ///< Channel off, input shorted
#define ADS1291_2_REGDEFAULT_RLD_SENS 0x23  ///< Chop @ fmod/16, RLD buffer on, LOFF off, RLD derivation from CH1 P+N
#define ADS1291_2_REGDEFAULT_LOFF_SENS 0x00 ///< Current source @ IN+, sink @ IN-, all LOFF channels disconnected
#define ADS1291_2_REGDEFAULT_LOFF_STAT 0x00 ///< Fmod = fclk/4 (for fclk = 512 kHz)
#define ADS1291_2_REGDEFAULT_RESP1 0x02     ///< Resp measurement disabled
#define ADS1291_2_REGDEFAULT_RESP2 0x87     ///< Keep offset correction enabled; internal RLD reference
#define ADS1291_2_REGDEFAULT_GPIO 0x00      ///< All GPIO set to output,

/* Diagnostic builds never replace the normal external-input default. */
#define ADS1292_INPUT_EXTERNAL 0
#define ADS1292_INPUT_SHORT 1
#define ADS1292_INPUT_TEST 2
#ifndef ADS1292_DIAGNOSTIC_MODE
#define ADS1292_DIAGNOSTIC_MODE ADS1292_INPUT_EXTERNAL
#endif
#if ADS1292_DIAGNOSTIC_MODE < 0 || ADS1292_DIAGNOSTIC_MODE > 2
#error "Invalid ADS1292 diagnostic mode"
#endif

typedef struct {
    uint8_t registers[ADS1292_NUM_REGS];
    uint16_t mismatch_mask; /* Bit n identifies register n. */
    uint8_t mode;
    bool verified;
    bool offset_calibrated;
} ads1292_diagnostics_t;
extern volatile ads1292_diagnostics_t ads1292_diagnostics;

#if ADS1291_2_REGDEFAULT_CONFIG1 == 0x00
#define ADS1292_SAMPLING_RATE 125
#define ICM20948_SAMPLING_DIVIDER 5
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x01
#define ADS1292_SAMPLING_RATE 250
#define ICM20948_SAMPLING_DIVIDER 5
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x02
#define ADS1292_SAMPLING_RATE 500
#define ICM20948_SAMPLING_DIVIDER 40
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x03
#define ADS1292_SAMPLING_RATE 1000
#define ICM20948_SAMPLING_DIVIDER 80
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x04
#define ADS1292_SAMPLING_RATE 2000
#define ICM20948_SAMPLING_DIVIDER 160
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x05
#define ADS1292_SAMPLING_RATE 4000
#define ICM20948_SAMPLING_DIVIDER 320
#elif ADS1291_2_REGDEFAULT_CONFIG1 == 0x06
#define ADS1292_SAMPLING_RATE 8000
#define ICM20948_SAMPLING_DIVIDER 640
#endif

#define ADS1292_DIVIDER_125HZ (ADS1292_SAMPLING_RATE / 125)
#if !(ADS1291_2_REGDEFAULT_CONFIG1 == 0x00)
#define ADS1292_DIVIDER_250HZ (ADS1292_SAMPLING_RATE / 250)
#endif

typedef struct {
    uint8_t nChs; // ADS1291 or 2ch
    // Modifiable registers KEEP ORDER & POSITION!
    uint8_t CONFIG1;
    uint8_t CONFIG2;
    uint8_t CH1SET;
    uint8_t CH2SET;
    uint8_t RLD_SENS;
    
    uint8_t state;
} ads129x_info_t;

/* Requires successful hardware readback during initialization. */
bool ads1292_recording_ready(const ads129x_info_t *info);

// Function prototypes
void ads1292_init_registers(void);

void ads1292_update_registers(ads129x_info_t *info);

// Initializes SPI, registers, and allocates memory in the heap
void ads1292_initialize(ads129x_info_t *info);

// Frees memory allocated in the heap
void ads1292_uninitialize(void);

void ads1292_standby(void);

void ads1292_wakeup(void);

void ads1292_soft_start_conversion(void);

void ads1292_stop_rdatac(void);

void ads1292_start_rdatac(void);

void ads1292_power_down(void);

void ads1292_power_up(void);

void ads1292_check_id(ads129x_info_t *info);

void ads1292_get_data(bool get_ch1, bool get_ch2, uint8_t *ch1_buffer, uint8_t *ch2_buffer, uint16_t *buf_count);

/* Main-context owner; consume the result before issuing another SPI command. */
uint32_t ads1292_read_begin(void);
bool ads1292_read_pending(void);
void ads1292_read_cancel(void);
bool ads1292_read_take(uint8_t sample[9]);
void ads1292_read_stamp_source(bool (*clock)(uint64_t *), uint32_t (*count)(void));
bool ads1292_read_take_timed(uint8_t sample[9], uint32_t *count, uint64_t *finished_us);

#endif /* ADS1292_H_ */
