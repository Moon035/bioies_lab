#include "sample_blocks.h"
#include "tx_queue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint64_t checks;
#define CHECK(x) do { ++checks; assert(x); } while (0)

static sample_blocks_t pool_new(unsigned count, unsigned format)
{
    sample_blocks_t pool;
    const sb_config_t config = {1, (uint16_t)count, 1, (uint8_t)format};
    CHECK(sample_blocks_init(&pool, &config) == SB_OK);
    return pool;
}

static void check_pool(const sample_blocks_t *pool, uint64_t released)
{
    unsigned ready = 0, copying = 0, filling = 0;
    uint64_t retained = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const sb_slot_t *slot = &pool->slots[i];
        CHECK(slot->state >= SB_FREE && slot->state <= SB_COPYING);
        if (slot->state != SB_FREE) {
            CHECK(slot->block.sample_count > 0 && slot->block.sample_count <= pool->config.samples_per_block);
            retained += slot->block.sample_count;
        }
        if (slot->state == SB_FILLING) {
            ++filling;
            CHECK(pool->filling == (int8_t)i && slot->block.sample_count < pool->config.samples_per_block);
        }
        ready += slot->state == SB_READY;
        copying += slot->state == SB_COPYING;
    }
    CHECK(filling <= 1 && copying <= 1 && ready == pool->ready_count);
    CHECK((pool->filling < 0) == (filling == 0));
    CHECK(pool->samples_accepted == retained + released);
    CHECK(!pool->faulted || !pool->running);
    for (unsigned i = 0; i < ready; ++i) {
        const unsigned slot = pool->ready[(pool->ready_head + i) % 2];
        CHECK(slot < 2 && pool->slots[slot].state == SB_READY);
        if (i) CHECK(slot != pool->ready[pool->ready_head]);
    }
}

static void ownership_and_stop(void)
{
    sample_blocks_t pool = pool_new(2, BIOIES_FORMAT_ECG24);
    sb_lease_t a, b, old;
    CHECK(sample_blocks_take(&pool, &a) == SB_EMPTY);
    CHECK(sample_blocks_append(&pool, 0, 100, -1) == SB_OK);
    CHECK(sample_blocks_append(&pool, 1, 4100, -2) == SB_OK);
    CHECK(sample_blocks_take(&pool, &a) == SB_OK);
    old = a;
    bioies_sample_block_t snapshot = *a.block;
    CHECK(sample_blocks_append(&pool, 2, 8100, -3) == SB_OK);
    CHECK(memcmp(&snapshot, a.block, sizeof snapshot) == 0);
    CHECK(sample_blocks_take(&pool, &b) == SB_BUSY);
    CHECK(sample_blocks_stop(&pool) == SB_OK);
    CHECK(sample_blocks_stop(&pool) == SB_OK);
    CHECK(pool.blocks_sealed == 2 && pool.partial_blocks == 1);
    CHECK(sample_blocks_retry(&pool, &a) == SB_OK);
    CHECK(sample_blocks_release(&pool, &old) == SB_STALE);
    CHECK(sample_blocks_take(&pool, &a) == SB_OK);
    CHECK(a.block->packet_sequence == 0);
    CHECK(sample_blocks_release(&pool, &old) == SB_STALE);
    CHECK(sample_blocks_release(&pool, &a) == SB_OK);
    CHECK(sample_blocks_release(&pool, &a) == SB_STALE);
    CHECK(sample_blocks_take(&pool, &b) == SB_OK);
    CHECK(b.block->packet_sequence == 1 && b.block->sample_count == 1);
    CHECK(b.block->flags == BIOIES_FLAG_PARTIAL && b.block->samples[0].raw_value == -3);
    CHECK(sample_blocks_release(&pool, &b) == SB_OK);
    CHECK(sample_blocks_append(&pool, 3, 12100, 0) == SB_STOPPED);
    check_pool(&pool, 3);
}

static void faults_and_boundaries(void)
{
    sample_blocks_t pool = pool_new(1, BIOIES_FORMAT_PPG16);
    sb_lease_t lease;
    CHECK(sample_blocks_append(&pool, 0, 0, 1) == SB_OK);
    CHECK(sample_blocks_append(&pool, 1, 10000, 2) == SB_OK);
    sb_slot_t before[2];
    memcpy(before, pool.slots, sizeof before);
    CHECK(sample_blocks_append(&pool, 2, 20000, 3) == SB_FULL);
    CHECK(memcmp(before, pool.slots, sizeof before) == 0);
    CHECK(pool.faulted && pool.full_faults == 1 && pool.samples_rejected == 1);
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK);
    CHECK(lease.block->samples[0].raw_value == 1);
    CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
    CHECK(sample_blocks_append(&pool, 2, 20000, 3) == SB_STOPPED);

    pool = pool_new(4, BIOIES_FORMAT_PPG16);
    CHECK(sample_blocks_append(&pool, UINT32_MAX, 10, -32768) == SB_OK);
    CHECK(sample_blocks_append(&pool, 0, 20, 32767) == SB_OK);
    CHECK(sample_blocks_append(&pool, 2, 30, 0) == SB_OK);
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK);
    CHECK(lease.block->first_sample_index == UINT32_MAX && lease.block->sample_count == 2);
    CHECK(lease.block->flags == BIOIES_FLAG_PARTIAL);
    CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
    CHECK(sample_blocks_stop(&pool) == SB_OK);
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK);
    CHECK(lease.block->flags == (BIOIES_FLAG_GAP_BEFORE | BIOIES_FLAG_PARTIAL));
    CHECK(lease.block->first_sample_index == 2);
    CHECK(sample_blocks_release(&pool, &lease) == SB_OK);

    pool = pool_new(4, BIOIES_FORMAT_ECG24);
    CHECK(sample_blocks_append(&pool, 0, 0, 0) == SB_OK);
    CHECK(sample_blocks_append(&pool, 1, 65535, 0) == SB_OK);
    CHECK(sample_blocks_append(&pool, 2, 65536, 0) == SB_OK);
    CHECK(pool.blocks_sealed == 1 && pool.slots[(unsigned)pool.filling].block.flags == 0);
    CHECK(sample_blocks_append(&pool, 2, 70000, 0) == SB_INVALID);
    CHECK(pool.faulted && !pool.running && pool.blocks_sealed == 2);
    check_pool(&pool, 0);

    for (unsigned bad = 0; bad < 5; ++bad) {
        pool = pool_new(4, BIOIES_FORMAT_PPG16);
        CHECK(sample_blocks_append(&pool, 100, 100, 0) == SB_OK);
        const uint64_t tick = bad == 0 ? 100 : bad == 1 ? UINT64_MAX : 200;
        const uint32_t index = bad == 2 ? 99 : 101;
        const int32_t value = bad == 3 ? 32768 : bad == 4 ? -32769 : 0;
        CHECK(sample_blocks_append(&pool, index, tick, value) == SB_INVALID);
        CHECK(pool.invalid_faults == 1 && pool.samples_accepted == 1 && pool.partial_blocks == 1);
    }
    pool = pool_new(1, BIOIES_FORMAT_ECG24);
    pool.next_sequence = UINT32_MAX;
    CHECK(sample_blocks_append(&pool, 1, INT64_MAX - 1, 0) == SB_OK);
    CHECK(sample_blocks_append(&pool, 2, INT64_MAX, 0) == SB_OK);
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK && lease.block->packet_sequence == UINT32_MAX);
    CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK && lease.block->packet_sequence == 0);
}

static void queue_retries(void)
{
    tx_queue_t queue, foreign;
    tx_queue_init(&queue);
    tx_queue_init(&foreign);
    tx_lease_t lease, old;
    CHECK(tx_queue_begin(&queue, &lease) == TX_EMPTY);
    uint8_t bytes[] = {1, 2, 3};
    CHECK(tx_queue_push(&queue, bytes, sizeof bytes) == TX_OK);
    bytes[0] = 99;
    CHECK(tx_queue_begin(&queue, &lease) == TX_OK && lease.bytes[0] == 1);
    old = lease;
    CHECK(tx_queue_begin(&queue, &lease) == TX_BUSY);
    CHECK(tx_queue_finish(&foreign, &lease, TX_ACCEPTED) == TX_STALE);
    CHECK(tx_queue_finish(&queue, &lease, (tx_outcome_t)99) == TX_INVALID);
    CHECK(queue.active);
    CHECK(tx_queue_finish(&queue, &lease, TX_NO_RESOURCES) == TX_BLOCKED);
    CHECK(queue.count == 1 && queue.accepted == 0 && queue.attempts == 1);
    CHECK(tx_queue_begin(&queue, &lease) == TX_BLOCKED);
    CHECK(tx_queue_on_ready(&queue) == TX_OK);
    CHECK(tx_queue_begin(&queue, &lease) == TX_OK);
    CHECK(tx_queue_finish(&queue, &old, TX_ACCEPTED) == TX_STALE);
    CHECK(lease.bytes[0] == 1 && lease.length == 3);
    CHECK(tx_queue_finish(&queue, &lease, TX_ACCEPTED) == TX_OK);
    CHECK(queue.count == 0 && queue.accepted == 1 && queue.accepted_bytes == 3);
    CHECK(tx_queue_finish(&queue, &lease, TX_ACCEPTED) == TX_STALE);

    CHECK(tx_queue_push(&queue, bytes, sizeof bytes) == TX_OK);
    CHECK(tx_queue_begin(&queue, &lease) == TX_OK);
    CHECK(tx_queue_on_ready(&queue) == TX_OK);
    CHECK(tx_queue_finish(&queue, &lease, TX_NO_RESOURCES) == TX_OK);
    CHECK(!queue.blocked && queue.accepted == 1);
    CHECK(tx_queue_begin(&queue, &lease) == TX_OK);
    CHECK(tx_queue_finish(&queue, &lease, TX_FATAL) == TX_FAULT);
    CHECK(queue.count == 1 && queue.fatal_errors == 1);
    CHECK(tx_queue_push(&queue, bytes, sizeof bytes) == TX_FAULT);
    CHECK(tx_queue_begin(&queue, &lease) == TX_FAULT);
    CHECK(tx_queue_on_ready(&queue) == TX_FAULT);
}

static void queue_full_and_fifo(void)
{
    tx_queue_t queue;
    tx_queue_init(&queue);
    uint8_t bytes[244];
    memset(bytes, 7, sizeof bytes);
    CHECK(tx_queue_push(&queue, bytes, 0) == TX_INVALID);
    CHECK(tx_queue_push(&queue, bytes, 245) == TX_INVALID);
    CHECK(tx_queue_push(&queue, NULL, 1) == TX_INVALID);
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
        for (unsigned i = 0; i < 8; ++i) {
            bytes[0] = (uint8_t)i;
            CHECK(tx_queue_push(&queue, bytes, sizeof bytes) == TX_OK);
        }
        tx_packet_t before[8];
        memcpy(before, queue.packets, sizeof before);
        CHECK(tx_queue_push(&queue, bytes, sizeof bytes) == TX_FULL);
        CHECK(memcmp(before, queue.packets, sizeof before) == 0);
        for (unsigned i = 0; i < 8; ++i) {
            tx_lease_t lease;
            CHECK(tx_queue_begin(&queue, &lease) == TX_OK);
            CHECK(lease.bytes[0] == i);
            CHECK(tx_queue_finish(&queue, &lease, TX_ACCEPTED) == TX_OK);
        }
    }
    CHECK(queue.accepted == 800 && queue.full_events == 100 && queue.high_watermark == 8);
}

static void invalid_calls_and_stale_handles(void)
{
    sample_blocks_t pool = pool_new(1, BIOIES_FORMAT_PPG16);
    sample_blocks_t other = pool_new(1, BIOIES_FORMAT_PPG16);
    const sb_config_t invalid[] = {{0, 1, 1, 2}, {1, 0, 1, 2}, {1, 54, 1, 2},
        {1, 43, 1, 1}, {1, 1, 0, 2}, {1, 1, 9, 2}, {1, 1, 1, 3}};
    sample_blocks_t before = pool;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        CHECK(sample_blocks_init(&pool, &invalid[i]) == SB_INVALID);
        CHECK(memcmp(&before, &pool, sizeof pool) == 0);
    }
    CHECK(sample_blocks_init(NULL, &invalid[0]) == SB_INVALID);
    CHECK(sample_blocks_init(&pool, NULL) == SB_INVALID);
    CHECK(sample_blocks_append(NULL, 0, 0, 0) == SB_INVALID);
    CHECK(sample_blocks_stop(NULL) == SB_INVALID);
    CHECK(sample_blocks_take(&pool, NULL) == SB_INVALID);
    CHECK(sample_blocks_release(&pool, NULL) == SB_STALE);
    CHECK(sample_blocks_retry(&pool, NULL) == SB_STALE);
    CHECK(sample_blocks_append(&pool, 0, 0, 0) == SB_OK);
    sb_lease_t lease;
    CHECK(sample_blocks_take(&pool, &lease) == SB_OK);
    CHECK(sample_blocks_release(&other, &lease) == SB_STALE);
    sb_lease_t forged = lease;
    forged.slot = 2;
    CHECK(sample_blocks_release(&pool, &forged) == SB_STALE);
    forged = lease;
    forged.block = NULL;
    CHECK(sample_blocks_retry(&pool, &forged) == SB_STALE);
    CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
    CHECK(sample_blocks_append(&pool, 1, 1, 0) == SB_OK);
    pool.next_generation = UINT64_MAX;
    CHECK(sample_blocks_take(&pool, &lease) == SB_INVALID);
    CHECK(pool.ready_count == 1);

    tx_queue_t queue;
    tx_queue_init(&queue);
    tx_lease_t tx;
    uint8_t byte = 0;
    CHECK(tx_queue_begin(NULL, &tx) == TX_INVALID);
    CHECK(tx_queue_begin(&queue, NULL) == TX_INVALID);
    CHECK(tx_queue_finish(NULL, &tx, TX_ACCEPTED) == TX_INVALID);
    CHECK(tx_queue_on_ready(NULL) == TX_INVALID);
    CHECK(tx_queue_push(&queue, &byte, 1) == TX_OK);
    queue.generation = UINT64_MAX;
    CHECK(tx_queue_begin(&queue, &tx) == TX_INVALID);
    CHECK(queue.count == 1 && !queue.active && queue.attempts == 0);

    for (unsigned format = 1; format <= 2; ++format) {
        const unsigned maximum = format == BIOIES_FORMAT_ECG24 ? 42 : 53;
        pool = pool_new(maximum, format);
        for (unsigned i = 0; i < maximum; ++i) {
            CHECK(sample_blocks_append(&pool, i, i, (int32_t)i) == SB_OK);
        }
        CHECK(sample_blocks_take(&pool, &lease) == SB_OK);
        uint8_t encoded[BIOIES_MAX_PACKET_BYTES];
        size_t length;
        CHECK(bioies_encode_block(lease.block, encoded, sizeof encoded, &length) == BIOIES_OK);
        CHECK(length == (format == BIOIES_FORMAT_ECG24 ? 242 : 244));
        CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
    }
}

/* Model the future controller's explicit FULL -> stop policy. */
static tx_result_t transfer_one(sample_blocks_t *pool, tx_queue_t *queue)
{
    sb_lease_t lease;
    const sb_result_t result = sample_blocks_take(pool, &lease);
    if (result == SB_EMPTY) return TX_EMPTY;
    CHECK(result == SB_OK);
    uint8_t bytes[BIOIES_MAX_PACKET_BYTES];
    size_t length;
    CHECK(bioies_encode_block(lease.block, bytes, sizeof bytes, &length) == BIOIES_OK);
    const tx_result_t pushed = tx_queue_push(queue, bytes, length);
    if (pushed == TX_OK) {
        CHECK(sample_blocks_release(pool, &lease) == SB_OK);
    } else {
        CHECK(sample_blocks_retry(pool, &lease) == SB_OK);
        CHECK(sample_blocks_stop(pool) == SB_OK);
    }
    return pushed;
}

static void accept_one(tx_queue_t *queue, uint32_t *expected_index, uint32_t *expected_packet,
                       unsigned period_us, bool retry)
{
    tx_lease_t lease;
    CHECK(tx_queue_begin(queue, &lease) == TX_OK);
    uint8_t original[BIOIES_MAX_PACKET_BYTES];
    memcpy(original, lease.bytes, lease.length);
    if (retry) {
        CHECK(tx_queue_finish(queue, &lease, TX_NO_RESOURCES) == TX_BLOCKED);
        CHECK(tx_queue_on_ready(queue) == TX_OK);
        CHECK(tx_queue_begin(queue, &lease) == TX_OK);
        CHECK(memcmp(original, lease.bytes, lease.length) == 0);
    }
    bioies_sample_block_t block;
    CHECK(bioies_decode_block(lease.bytes, lease.length, &block) == BIOIES_OK);
    CHECK(block.first_sample_index == *expected_index);
    CHECK(block.packet_sequence == (*expected_packet)++);
    for (unsigned i = 0; i < block.sample_count; ++i) {
        CHECK(block.samples[i].raw_value == (int32_t)*expected_index);
        CHECK(block.first_tick_us + block.samples[i].delta_us == (uint64_t)*expected_index * period_us);
        ++*expected_index;
    }
    CHECK(tx_queue_finish(queue, &lease, TX_ACCEPTED) == TX_OK);
}

static void end_to_end_blocks(void)
{
    for (unsigned format = 1; format <= 2; ++format) {
        const unsigned batch = format == 1 ? 10 : 4;
        const unsigned period_us = format == 1 ? 4000 : 10000;
        sample_blocks_t pool = pool_new(batch, format);
        tx_queue_t queue;
        tx_queue_init(&queue);
        uint32_t expected_index = 0, expected_packet = 0;
        for (uint32_t i = 0; i < 10003; ++i) {
            CHECK(sample_blocks_append(&pool, i, (uint64_t)i * period_us, (int32_t)i) == SB_OK);
            const tx_result_t result = transfer_one(&pool, &queue);
            CHECK(result == TX_OK || result == TX_EMPTY);
            if (queue.count) accept_one(&queue, &expected_index, &expected_packet, period_us, i % 3 == 0);
        }
        CHECK(sample_blocks_stop(&pool) == SB_OK);
        CHECK(transfer_one(&pool, &queue) == TX_OK);
        accept_one(&queue, &expected_index, &expected_packet, period_us, true);
        CHECK(expected_index == 10003 && pool.samples_accepted == expected_index);
        CHECK(pool.partial_blocks == 1 && queue.count == 0 && !pool.faulted);
        check_pool(&pool, expected_index);

        pool = pool_new(batch, format);
        tx_queue_init(&queue);
        expected_index = 0;
        expected_packet = 0;
        for (uint32_t i = 0; pool.running; ++i) {
            CHECK(i < 1000);
            CHECK(sample_blocks_append(&pool, i, (uint64_t)i * period_us, (int32_t)i) == SB_OK);
            const tx_result_t result = transfer_one(&pool, &queue);
            CHECK(result == TX_OK || result == TX_EMPTY || result == TX_FULL);
        }
        CHECK(queue.full_events == 1 && pool.ready_count == 1);
        CHECK(sample_blocks_append(&pool, 1000, 10000000, 0) == SB_STOPPED);
        while (queue.count) accept_one(&queue, &expected_index, &expected_packet, period_us, true);
        CHECK(transfer_one(&pool, &queue) == TX_OK);
        accept_one(&queue, &expected_index, &expected_packet, period_us, false);
        CHECK(expected_index == pool.samples_accepted && queue.count == 0);
        check_pool(&pool, expected_index);
    }
}

/* Each operation represents one caller-serialized critical section. */
static void exhaustive_pool_schedules(void)
{
    for (unsigned batch = 1; batch <= 4; batch *= 2) {
        for (unsigned schedule = 0; schedule < 78125; ++schedule) {
            sample_blocks_t pool = pool_new(batch, BIOIES_FORMAT_PPG16);
            sb_lease_t lease = {0};
            bool held = false;
            bioies_sample_block_t snapshot = {0};
            unsigned code = schedule, next = 0;
            uint64_t released = 0;
            uint32_t next_packet = 0;
            for (unsigned step = 0; step < 7; ++step, code /= 5) {
                switch (code % 5) {
                case 0:
                    if (sample_blocks_append(&pool, next, next * 10000, (int32_t)next) == SB_OK) ++next;
                    break;
                case 1:
                    if (sample_blocks_take(&pool, &lease) == SB_OK) {
                        CHECK(!held && lease.block->packet_sequence == next_packet);
                        held = true;
                        snapshot = *lease.block;
                    }
                    break;
                case 2:
                    if (held) {
                        released += lease.block->sample_count;
                        CHECK(sample_blocks_release(&pool, &lease) == SB_OK);
                        held = false;
                        ++next_packet;
                    }
                    break;
                case 3:
                    if (held) { CHECK(sample_blocks_retry(&pool, &lease) == SB_OK); held = false; }
                    break;
                case 4: CHECK(sample_blocks_stop(&pool) == SB_OK); break;
                }
                if (held) CHECK(memcmp(&snapshot, lease.block, sizeof snapshot) == 0);
                check_pool(&pool, released);
            }
        }
    }
}

static void exhaustive_queue_schedules(void)
{
    for (unsigned schedule = 0; schedule < 117649; ++schedule) {
        tx_queue_t queue;
        tx_queue_init(&queue);
        tx_lease_t lease = {0};
        unsigned code = schedule, pushed = 0, popped = 0;
        bool held = false;
        for (unsigned step = 0; step < 6; ++step, code /= 7) {
            uint8_t value = (uint8_t)pushed;
            switch (code % 7) {
            case 0: if (tx_queue_push(&queue, &value, 1) == TX_OK) ++pushed; break;
            case 1: if (tx_queue_begin(&queue, &lease) == TX_OK) held = true; break;
            case 2:
            case 3:
            case 4:
                if (held) {
                    const tx_outcome_t outcome = code % 7 == 2 ? TX_ACCEPTED : code % 7 == 3 ? TX_NO_RESOURCES : TX_FATAL;
                    CHECK(lease.bytes[0] == popped);
                    (void)tx_queue_finish(&queue, &lease, outcome);
                    if (outcome == TX_ACCEPTED) ++popped;
                    held = false;
                }
                break;
            case 5: (void)tx_queue_on_ready(&queue); break;
            case 6: { tx_lease_t invalid = {0}; CHECK(tx_queue_finish(&queue, &invalid, TX_ACCEPTED) == TX_STALE); break; }
            }
            CHECK(queue.count == pushed - popped && queue.accepted == popped);
            CHECK(queue.active == held && queue.count <= TX_QUEUE_CAPACITY);
            if (held) CHECK(lease.bytes[0] == popped);
        }
    }
}

int main(void)
{
    ownership_and_stop();
    faults_and_boundaries();
    queue_retries();
    queue_full_and_fifo();
    invalid_calls_and_stale_handles();
    end_to_end_blocks();
    exhaustive_pool_schedules();
    exhaustive_queue_schedules();
    printf("PASS: buffer/queue boundaries; 234375 pool schedules; 117649 queue schedules; %llu assertions\n",
           (unsigned long long)checks);
    printf("Host sizes: sample_blocks=%zu bytes; tx_queue=%zu bytes\n", sizeof(sample_blocks_t), sizeof(tx_queue_t));
    return 0;
}
