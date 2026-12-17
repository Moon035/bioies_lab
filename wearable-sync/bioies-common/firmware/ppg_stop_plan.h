#ifndef BIOIES_PPG_STOP_PLAN_H
#define BIOIES_PPG_STOP_PLAN_H
#include <stdint.h>
#include "acquisition_config.h"

/* Counter starts at zero. Leave one full block to arm the hardware stop. */
static inline uint32_t ppg_stop_target(uint32_t count)
{
    return count + (2u * BIOIES_PPG_BLOCK_SAMPLES - count % BIOIES_PPG_BLOCK_SAMPLES);
}

/* Valid only within half the uint32 counter range of the target. */
static inline int ppg_stop_position(uint32_t count, uint32_t target)
{
    uint32_t delta = count - target;
    if (delta == 0) return 0;
    return delta < UINT32_C(0x80000000) ? 1 : -1;
}
#endif
