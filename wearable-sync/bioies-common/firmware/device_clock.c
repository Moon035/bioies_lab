#include "device_clock.h"
#include <stddef.h>
#include <limits.h>

void device_clock_init(device_clock_t *clock)
{
    if (clock != NULL) {
        *clock = (device_clock_t){0};
    }
}

bool device_clock_observe(device_clock_t *clock, uint32_t counter)
{
    if (clock == NULL || clock->faulted) {
        return false;
    }
    if (!clock->initialized) {
        clock->now_us = counter;
        clock->initialized = true;
        return true;
    }
    uint32_t delta = counter - (uint32_t)clock->now_us;
    if (delta >= UINT32_C(0x80000000) ||
        clock->now_us > (uint64_t)INT64_MAX - delta) {
        clock->faulted = true;
        return false;
    }
    clock->now_us += delta;
    return true;
}

bool device_clock_resolve(const device_clock_t *clock, uint32_t capture,
                          uint64_t *tick_us)
{
    if (clock == NULL || tick_us == NULL || !clock->initialized || clock->faulted) {
        return false;
    }
    uint32_t age = (uint32_t)clock->now_us - capture;
    if (age >= UINT32_C(0x80000000) || age > clock->now_us) {
        return false;
    }
    *tick_us = clock->now_us - age;
    return true;
}
