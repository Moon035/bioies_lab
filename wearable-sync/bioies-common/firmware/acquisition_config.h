#ifndef BIOIES_ACQUISITION_CONFIG_H
#define BIOIES_ACQUISITION_CONFIG_H

/* Batch ECG at 40 ms to reduce notification overhead at 500 Hz. */
#define BIOIES_ECG_RATE_HZ 500u
#define BIOIES_ECG_BLOCK_SAMPLES 20u
#define BIOIES_ECG_PACKET_BYTES (32u + 5u * BIOIES_ECG_BLOCK_SAMPLES)
#define BIOIES_ECG_SEND_BUDGET 3u
#define BIOIES_ECG_PERIOD_US (1000000u / BIOIES_ECG_RATE_HZ)
/* Reserve one quarter of the nominal period before the next conversion. */
#define BIOIES_ECG_READ_TIMEOUT_US (BIOIES_ECG_PERIOD_US * 3u / 4u)
#define BIOIES_PPG_RATE_HZ 100u
#define BIOIES_PPG_BLOCK_SAMPLES 4u
#define BIOIES_PPG_PERIOD_US (1000000u / BIOIES_PPG_RATE_HZ)

#endif
