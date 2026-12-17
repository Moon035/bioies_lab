#ifndef BIOIES_ACQUISITION_GUARD_H
#define BIOIES_ACQUISITION_GUARD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t event_count;
    uint64_t tick_us;
} acquisition_stamp_t;

typedef struct {
    acquisition_stamp_t pending;
    uint32_t last_count;
    uint32_t timeout_us;
    uint64_t last_tick;
    bool have_tick;
    bool busy;
    bool faulted;
} acquisition_guard_t;

/* Quiescent init; initial_count is read before enabling acquisition. */
bool acquisition_guard_init(acquisition_guard_t *guard, uint32_t initial_count,
                            uint32_t timeout_us);
/* Serialize calls. Counts and captures must come from one stable event snapshot. */
bool acquisition_guard_begin(acquisition_guard_t *guard, uint32_t event_count,
                             uint64_t tick_us);
/* Re-read the hardware event counter before accepting the completed SPI data. */
bool acquisition_guard_complete(acquisition_guard_t *guard, uint32_t event_count,
                                uint64_t now_us, acquisition_stamp_t *stamp);
bool acquisition_guard_poll(acquisition_guard_t *guard, uint64_t now_us);
void acquisition_guard_abort(acquisition_guard_t *guard);

#endif
