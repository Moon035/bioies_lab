#ifndef BIOIES_DEVICE_CLOCK_H
#define BIOIES_DEVICE_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t now_us;
    bool initialized;
    bool faulted;
} device_clock_t;

/* Serialize calls. Observe the 1 MHz counter more often than every 2^31 us. */
void device_clock_init(device_clock_t *clock);
bool device_clock_observe(device_clock_t *clock, uint32_t counter);
/* Capture must precede the latest observation by less than 2^31 us. */
bool device_clock_resolve(const device_clock_t *clock, uint32_t capture,
                          uint64_t *tick_us);

#endif
