#include "acquisition_pipeline.h"
#include "acquisition_config.h"
#include <assert.h>
#include <stdio.h>

static unsigned drain_limit(acquisition_pipeline_t *p, unsigned expected, unsigned limit)
{
    tx_lease_t lease;
    while (limit-- && tx_queue_begin(&p->tx, &lease) == TX_OK) {
        bioies_sample_block_t block;
        assert(bioies_decode_block(lease.bytes, lease.length, &block) == BIOIES_OK);
        assert(block.first_sample_index == expected);
        for (unsigned i = 0; i < block.sample_count; ++i) {
            assert(block.samples[i].raw_value == (int32_t)(expected + i));
            assert(block.first_tick_us + block.samples[i].delta_us == (expected + i) * 2000u);
        }
        expected += block.sample_count;
        assert(tx_queue_finish(&p->tx, &lease, TX_ACCEPTED) == TX_OK);
    }
    return expected;
}

static unsigned drain(acquisition_pipeline_t *p, unsigned expected)
{
    return drain_limit(p, expected, TX_QUEUE_CAPACITY);
}

static void transient_backpressure(unsigned block_size, unsigned format)
{
    acquisition_pipeline_t p;
    acquisition_pipeline_init(&p);
    sb_config_t config = {1, block_size, 1, format};
    assert(acquisition_pipeline_start(&p, &config));
    const unsigned queued_samples = TX_QUEUE_CAPACITY * block_size;
    for (unsigned i = 0; i < queued_samples + block_size; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    assert(!p.faulted && p.tx.count == TX_QUEUE_CAPACITY && p.blocks.ready_count == 1);
    unsigned count = drain(&p, 0);
    assert(count == queued_samples && acquisition_pipeline_pump(&p));
    for (unsigned i = queued_samples + block_size; i < queued_samples + 2 * block_size; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    assert(!p.faulted && drain(&p, count) == queued_samples + 2 * block_size);
    acquisition_pipeline_stop(&p);
}

int main(void)
{
    acquisition_pipeline_t p;
    acquisition_pipeline_init(&p);
    sb_config_t config = {1, 10, 1, BIOIES_FORMAT_ECG24};
    assert(acquisition_pipeline_start(&p, &config));
    assert(!acquisition_pipeline_start(&p, &config));
    const unsigned capacity_samples = (TX_QUEUE_CAPACITY + 2u) * 10u;
    for (unsigned i = 0; i < capacity_samples; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    assert(!p.faulted && p.blocks.ready_count == 2 && p.tx.count == TX_QUEUE_CAPACITY);
    assert(!acquisition_pipeline_append(&p, capacity_samples, capacity_samples * 2000u,
                                       (int32_t)capacity_samples));
    assert(p.faulted && !p.blocks.running && p.tx.count == TX_QUEUE_CAPACITY);
    assert(p.fault == PIPELINE_FAULT_BUFFER_FULL);
    assert(p.blocks.samples_accepted == capacity_samples);
    assert(!acquisition_pipeline_start(&p, &config));
    unsigned count = drain(&p, 0);
    assert(count == TX_QUEUE_CAPACITY * 10u);
    assert(!acquisition_pipeline_start(&p, &config));
    assert(acquisition_pipeline_pump(&p));
    assert(drain(&p, count) == capacity_samples);
    config.stream_id = 2;
    assert(acquisition_pipeline_start(&p, &config));
    for (unsigned i = 0; i < 7; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    acquisition_pipeline_stop(&p);
    acquisition_pipeline_stop(&p);
    assert(acquisition_pipeline_pump(&p));
    tx_lease_t lease;
    assert(tx_queue_begin(&p.tx, &lease) == TX_OK);
    bioies_sample_block_t block;
    assert(bioies_decode_block(lease.bytes, lease.length, &block) == BIOIES_OK);
    assert(block.sample_count == 7 && (block.flags & BIOIES_FLAG_PARTIAL));
    assert(tx_queue_finish(&p.tx, &lease, TX_NO_RESOURCES) == TX_BLOCKED);
    assert(tx_queue_begin(&p.tx, &lease) == TX_BLOCKED);
    assert(tx_queue_on_ready(&p.tx) == TX_OK);
    assert(drain(&p, 0) == 7);
    assert(acquisition_pipeline_start(&p, &config));
    for (unsigned i = 0; i < capacity_samples - 10u; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    assert(!p.faulted && p.tx.count == TX_QUEUE_CAPACITY && p.blocks.ready_count == 1);
    count = drain(&p, 0);
    assert(count == TX_QUEUE_CAPACITY * 10u && acquisition_pipeline_pump(&p));
    for (unsigned i = capacity_samples - 10u; i < capacity_samples; ++i)
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
    assert(!p.faulted && drain(&p, count) == capacity_samples);
    acquisition_pipeline_stop(&p);
    transient_backpressure(BIOIES_ECG_BLOCK_SAMPLES, BIOIES_FORMAT_ECG24);
    transient_backpressure(BIOIES_PPG_BLOCK_SAMPLES, BIOIES_FORMAT_PPG16);
    /* A 300 ms radio pause then two sends per 44 ms must recover at 500 Hz. */
    acquisition_pipeline_init(&p);
    config.samples_per_block = BIOIES_ECG_BLOCK_SAMPLES;
    assert(acquisition_pipeline_start(&p, &config));
    count = 0;
    for (unsigned i = 0; i < 2500; ++i) {
        assert(acquisition_pipeline_append(&p, i, i * 2000u, (int32_t)i));
        if (i >= 150 && i % 22 == 0) {
            count = drain_limit(&p, count, 2);
            assert(acquisition_pipeline_pump(&p));
        }
    }
    acquisition_pipeline_stop(&p);
    count = drain(&p, count);
    assert(acquisition_pipeline_pump(&p));
    count = drain(&p, count);
    assert(count == 2500 && !p.faulted);
    /* Invalid samples and encoding failures retain distinct first causes. */
    acquisition_pipeline_init(&p);
    assert(acquisition_pipeline_start(&p, &config));
    assert(acquisition_pipeline_append(&p, 0, 0, 0));
    assert(!acquisition_pipeline_append(&p, 1, 0, 1));
    assert(p.fault == PIPELINE_FAULT_SAMPLE_INVALID);
    acquisition_pipeline_init(&p);
    assert(acquisition_pipeline_start(&p, &config));
    assert(acquisition_pipeline_append(&p, 0, 0, 0));
    acquisition_pipeline_stop(&p);
    p.blocks.slots[0].block.channel_id = 0;
    assert(!acquisition_pipeline_pump(&p));
    assert(p.fault == PIPELINE_FAULT_ENCODING);
    puts("PASS: pipeline queue-full preservation, restart guard, partial stop, transport retry");
    return 0;
}
