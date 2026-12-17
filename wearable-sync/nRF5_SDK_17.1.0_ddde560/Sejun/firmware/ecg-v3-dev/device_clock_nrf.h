#ifndef BIOIES_DEVICE_CLOCK_NRF_H
#define BIOIES_DEVICE_CLOCK_NRF_H
#include <stdbool.h>
#include <stdint.h>

uint32_t bio_clock_init(void);
bool bio_clock_now(uint64_t *tick_us);
void bio_clock_service_wake(bool enabled);
uint32_t bio_capture_init(uint32_t event_address);
uint32_t bio_capture_enable(bool enabled);
uint32_t bio_capture_count(void);
bool bio_capture_snapshot(uint32_t *count, uint64_t *tick_us);

#endif
