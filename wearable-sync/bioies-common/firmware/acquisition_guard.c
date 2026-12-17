#include "acquisition_guard.h"
#include <stddef.h>
#include <limits.h>

void acquisition_guard_abort(acquisition_guard_t *guard)
{
    if (guard != NULL) {
        guard->faulted = true;
        guard->busy = false;
    }
}

bool acquisition_guard_init(acquisition_guard_t *guard, uint32_t initial_count,
                            uint32_t timeout_us)
{
    if (guard == NULL || timeout_us == 0) {
        return false;
    }
    *guard = (acquisition_guard_t){.last_count = initial_count,
                                  .timeout_us = timeout_us};
    return true;
}

bool acquisition_guard_begin(acquisition_guard_t *guard, uint32_t event_count,
                             uint64_t tick_us)
{
    if (guard == NULL || guard->faulted) {
        return false;
    }
    if (guard->busy || event_count - guard->last_count != 1 ||
        tick_us > (uint64_t)INT64_MAX ||
        (guard->have_tick && tick_us <= guard->last_tick)) {
        acquisition_guard_abort(guard);
        return false;
    }
    guard->pending = (acquisition_stamp_t){event_count, tick_us};
    guard->busy = true;
    return true;
}

bool acquisition_guard_poll(acquisition_guard_t *guard, uint64_t now_us)
{
    if (guard == NULL || guard->faulted) {
        return false;
    }
    if (now_us > (uint64_t)INT64_MAX || (guard->busy &&
        (now_us < guard->pending.tick_us ||
         now_us - guard->pending.tick_us >= guard->timeout_us))) {
        acquisition_guard_abort(guard);
        return false;
    }
    return true;
}

bool acquisition_guard_complete(acquisition_guard_t *guard, uint32_t event_count,
                                uint64_t now_us, acquisition_stamp_t *stamp)
{
    if (guard == NULL || guard->faulted) {
        return false;
    }
    if (stamp == NULL || !guard->busy || event_count != guard->pending.event_count) {
        acquisition_guard_abort(guard);
        return false;
    }
    if (!acquisition_guard_poll(guard, now_us)) {
        return false;
    }
    *stamp = guard->pending;
    guard->last_count = stamp->event_count;
    guard->last_tick = stamp->tick_us;
    guard->have_tick = true;
    guard->busy = false;
    return true;
}
