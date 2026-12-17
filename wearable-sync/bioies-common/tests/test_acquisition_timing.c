#include "device_clock.h"
#include "acquisition_guard.h"
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>

static void test_clock(void)
{
    device_clock_t clock;
    uint64_t tick = 123;
    device_clock_init(&clock);
    assert(!device_clock_resolve(&clock, 0, &tick));
    assert(tick == 123);
    assert(device_clock_observe(&clock, UINT32_MAX - 10));
    assert(device_clock_observe(&clock, 20));
    assert(clock.now_us == (UINT64_C(1) << 32) + 20);
    assert(device_clock_resolve(&clock, UINT32_MAX - 2, &tick));
    assert(tick == UINT32_MAX - 2);
    assert(device_clock_resolve(&clock, 10, &tick));
    assert(tick == (UINT64_C(1) << 32) + 10);
    assert(!device_clock_resolve(&clock, 21, &tick));
    assert(!device_clock_observe(&clock, 19));
    assert(clock.faulted);
    assert(!device_clock_resolve(&clock, 10, &tick));
    device_clock_init(&clock);
    assert(device_clock_observe(&clock, 0));
    assert(!device_clock_resolve(&clock, UINT32_MAX, &tick));
    assert(!device_clock_observe(&clock, UINT32_C(0x80000000)));
    clock = (device_clock_t){.now_us = INT64_MAX, .initialized = true};
    assert(!device_clock_observe(&clock, (uint32_t)INT64_MAX + 1u));
    assert(!device_clock_observe(NULL, 0));
    assert(!device_clock_resolve(NULL, 0, &tick));
    device_clock_init(&clock);
    assert(device_clock_observe(&clock, 0));
    /* Multiple wraps with frequent observations, including previous-epoch captures. */
    uint64_t expected = 0;
    for (unsigned i = 0; i < 200000; ++i) {
        expected += 100003;
        assert(device_clock_observe(&clock, (uint32_t)expected));
        assert(clock.now_us == expected);
        assert(device_clock_resolve(&clock, (uint32_t)(expected - 4000), &tick));
        assert(tick == expected - 4000);
    }
}

static void test_guard(void)
{
    acquisition_guard_t guard;
    acquisition_stamp_t stamp;
    assert(!acquisition_guard_init(&guard, 0, 0));
    assert(acquisition_guard_init(&guard, UINT32_MAX, 3000));
    assert(acquisition_guard_begin(&guard, 0, 4000));
    assert(acquisition_guard_complete(&guard, 0, 4100, &stamp));
    assert(stamp.event_count == 0 && stamp.tick_us == 4000);
    assert(acquisition_guard_begin(&guard, 1, 8000));
    assert(!acquisition_guard_complete(&guard, 2, 8100, &stamp));
    assert(guard.faulted && !guard.busy);
    assert(!acquisition_guard_begin(&guard, 3, 12000));
    for (unsigned mode = 0; mode < 6; ++mode) {
        assert(acquisition_guard_init(&guard, 0, 3000));
        assert(acquisition_guard_begin(&guard, 1, 4000));
        switch (mode) {
        case 0: assert(!acquisition_guard_begin(&guard, 2, 8000)); break;
        case 1: assert(!acquisition_guard_poll(&guard, 7000)); break;
        case 2: assert(!acquisition_guard_complete(&guard, 1, 3999, &stamp)); break;
        case 3: assert(!acquisition_guard_complete(&guard, 1, 7000, &stamp)); break;
        case 4: assert(!acquisition_guard_complete(&guard, 1, 4100, NULL)); break;
        default: acquisition_guard_abort(&guard); break;
        }
        assert(guard.faulted && !guard.busy);
    }
    assert(acquisition_guard_init(&guard, 0, 3000));
    assert(!acquisition_guard_begin(&guard, 2, 4000));
    assert(acquisition_guard_init(&guard, 0, 3000));
    assert(!acquisition_guard_complete(&guard, 0, 0, &stamp));
    assert(acquisition_guard_init(&guard, 0, 3000));
    assert(acquisition_guard_begin(&guard, 1, 4000));
    assert(acquisition_guard_complete(&guard, 1, 6999, &stamp));
    assert(!acquisition_guard_begin(&guard, 2, 4000));
    assert(acquisition_guard_init(&guard, 0, 3000));
    for (uint32_t i = 1; i <= 100000; ++i) {
        uint64_t tick = (uint64_t)i * 4000;
        assert(acquisition_guard_begin(&guard, i, tick));
        assert(acquisition_guard_complete(&guard, i, tick + 100, &stamp));
        assert(stamp.event_count == i && stamp.tick_us == tick);
    }
}

int main(void)
{
    test_clock();
    test_guard();
    puts("PASS: 200000 clock observations, 100000 acquisition pairs, wrap/fault boundaries");
    return 0;
}
