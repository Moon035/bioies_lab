#include "ppg_dma_guard.h"
#include "ppg_stop_plan.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static void normal(void)
{
    ppg_dma_guard_t guard;
    ppg_dma_lease_t lease;
    uint32_t count = UINT32_MAX - 2u;
    assert(ppg_dma_guard_init(&guard, count));
    for (uint32_t block = 0; block < 100000; ++block) {
        uint8_t slot = (uint8_t)(block % 2u);
        count += PPG_DMA_SAMPLES;
        uint64_t last_tick = ((uint64_t)block + 1u) * 40000u;
        assert(ppg_dma_guard_done(&guard, slot, 4, count, last_tick));
        assert(ppg_dma_guard_take(&guard, &lease));
        assert(lease.first_index == (uint64_t)block * 4u);
        assert(lease.first_tick_us == last_tick - 30000u);
        assert(lease.slot == slot);
        ppg_dma_lease_t other;
        assert(!ppg_dma_guard_take(&guard, &other));
        assert(ppg_dma_guard_release(&guard, &lease));
        assert(ppg_dma_guard_rearm(&guard, slot));
    }
    assert(guard.accepted_samples == 400000);
    assert(guard.copied_samples == 400000);
    assert(ppg_dma_guard_stop(&guard, count));
    assert(!ppg_dma_guard_take(&guard, &lease));
}

static void stalled_consumer(void)
{
    ppg_dma_guard_t guard;
    ppg_dma_lease_t lease;
    assert(ppg_dma_guard_init(&guard, 0));
    assert(ppg_dma_guard_done(&guard, 0, 4, 4, 40000));
    assert(!ppg_dma_guard_done(&guard, 1, 4, 8, 80000));
    assert(guard.faulted && !guard.running);
    assert(guard.accepted_samples == 8);
    assert(!ppg_dma_guard_rearm(&guard, 0));
    for (unsigned i = 0; i < 2; ++i) {
        assert(ppg_dma_guard_take(&guard, &lease));
        assert(lease.slot == i && lease.first_index == i * 4u);
        assert(ppg_dma_guard_release(&guard, &lease));
    }
    assert(guard.copied_samples == 8);
    assert(!ppg_dma_guard_stop(&guard, 8));
    assert(guard.unaccounted_triggers == 0);
}

static void invalid_completions(void)
{
    ppg_dma_guard_t guard;
    for (unsigned scenario = 0; scenario < 7; ++scenario) {
        assert(ppg_dma_guard_init(&guard, 0));
        uint8_t slot = scenario == 0 ? 1 : scenario == 1 ? 2 : 0;
        uint16_t size = scenario == 2 ? 3 : 4;
        uint32_t count = scenario == 3 ? 5 : scenario == 4 ? 3 : 4;
        uint64_t tick = scenario == 5 ? 29999 : 40000;
        if (scenario == 6) assert(ppg_dma_guard_stop(&guard, 0));
        assert(!ppg_dma_guard_done(&guard, slot, size, count, tick));
        assert(guard.faulted && guard.accepted_samples == 0);
    }
    assert(ppg_dma_guard_init(&guard, 0));
    assert(ppg_dma_guard_done(&guard, 0, 4, 4, 40000));
    assert(!ppg_dma_guard_done(&guard, 1, 4, 8, 80001));
    assert(guard.accepted_samples == 4);
}

static void lease_errors(void)
{
    ppg_dma_guard_t guard;
    ppg_dma_lease_t old, current;
    assert(ppg_dma_guard_init(&guard, 0));
    assert(ppg_dma_guard_done(&guard, 0, 4, 4, 40000));
    assert(ppg_dma_guard_take(&guard, &old));
    assert(ppg_dma_guard_release(&guard, &old));
    assert(ppg_dma_guard_rearm(&guard, 0));
    assert(ppg_dma_guard_done(&guard, 1, 4, 8, 80000));
    assert(ppg_dma_guard_take(&guard, &current));
    assert(ppg_dma_guard_release(&guard, &current));
    assert(ppg_dma_guard_rearm(&guard, 1));
    assert(ppg_dma_guard_done(&guard, 0, 4, 12, 120000));
    assert(ppg_dma_guard_take(&guard, &current));
    assert(!ppg_dma_guard_release(&guard, &old));
    assert(guard.slots[0].state == PPG_DMA_COPYING);
    assert(ppg_dma_guard_release(&guard, &current));
    assert(guard.copied_samples == 12);

    assert(ppg_dma_guard_init(&guard, 0));
    assert(ppg_dma_guard_done(&guard, 0, 4, 4, 40000));
    assert(!ppg_dma_guard_rearm(&guard, 0));
    assert(guard.slots[0].state == PPG_DMA_READY);
}

static void stops(void)
{
    ppg_dma_guard_t guard;
    ppg_dma_lease_t lease;
    for (uint32_t partial = 0; partial < 4; ++partial) {
        assert(ppg_dma_guard_init(&guard, 0));
        assert(ppg_dma_guard_done(&guard, 0, 4, 4, 40000));
        assert(ppg_dma_guard_stop(&guard, 4 + partial) == (partial == 0));
        assert(guard.unaccounted_triggers == partial);
        assert(ppg_dma_guard_take(&guard, &lease));
        assert(ppg_dma_guard_release(&guard, &lease));
        assert(guard.copied_samples == 4);
    }
    assert(!ppg_dma_guard_init(NULL, 0));
    assert(!ppg_dma_guard_done(NULL, 0, 4, 4, 40000));
    assert(!ppg_dma_guard_take(NULL, &lease));
    assert(!ppg_dma_guard_release(NULL, &lease));
    assert(!ppg_dma_guard_rearm(NULL, 0));
    assert(!ppg_dma_guard_stop(NULL, 0));
}

static void stop_plans(void)
{
    for (uint32_t base = 0; base < 10000; base += 4) {
        for (uint32_t phase = 0; phase < 4; ++phase) {
            uint32_t count = base + phase;
            uint32_t target = ppg_stop_target(count);
            assert(target % 4u == 0);
            assert(target - count >= 5u && target - count <= 8u);
            assert(ppg_stop_position(count, target) == -1);
            assert(ppg_stop_position(target, target) == 0);
            assert(ppg_stop_position(target + 1u, target) == 1);
        }
    }
    for (uint32_t phase = 0; phase < 4; ++phase) {
        uint32_t count = UINT32_MAX - 3u + phase;
        uint32_t target = ppg_stop_target(count);
        assert(target == 4u);
        assert(ppg_stop_position(count, target) == -1);
        assert(ppg_stop_position(4u, target) == 0);
        ppg_dma_guard_t guard;
        ppg_dma_lease_t lease;
        assert(ppg_dma_guard_init(&guard, UINT32_MAX - 3u));
        for (uint8_t slot = 0; slot < 2; ++slot) {
            uint32_t completed = slot == 0 ? 0u : 4u;
            assert(ppg_dma_guard_done(&guard, slot, 4, completed, (slot + 1u) * 40000u));
            assert(ppg_dma_guard_take(&guard, &lease));
            assert(ppg_dma_guard_release(&guard, &lease));
            assert(ppg_dma_guard_rearm(&guard, slot));
        }
        assert(ppg_dma_guard_stop(&guard, target));
        assert(guard.unaccounted_triggers == 0);
    }
}

int main(void)
{
    normal();
    stalled_consumer();
    invalid_completions();
    lease_errors();
    stops();
    stop_plans();
    puts("PPG DMA guard: PASS (100000 blocks / 400000 samples + fault cases)");
    return 0;
}
