#include<zephyr/kernel.h>
#include<zephyr/device.h>
#include<zephyr/devicetree.h>
#include<zephyr/drivers/adc.h>
#include<zephyr/sys/printk.h>

#define ADC_NODE DT_PATH(zephyr_user)
#define SAMPLE_COUNT 5

static const struct adc_dt_spec adc_channel =
    ADC_DT_SPEC_GET_BY_IDX(ADC_NODE, 0);

int main(){
    if(!adc_is_ready_dt(&adc_channel)){
        printk("ADC device is not ready\n");
        return 0;
    }

    int ret = adc_channel_setup_dt(&adc_channel);
    if(ret < 0){
        printk("ADC channel setup failed: %d\n", ret);
        return 0;
    }

    int16_t samples[SAMPLE_COUNT];
    const struct adc_sequence_options options = {
        .interval_us = 100000, // 100000 us = 100 ms
        .extra_samplings = SAMPLE_COUNT - 1,
    };

    struct adc_sequence sequence = {
        .buffer = samples,
        .buffer_size = sizeof(samples),
        .options = &options,
    };

        ret = adc_sequence_init_dt(&adc_channel, &sequence);
        if(ret < 0){
            printk("ADC sequence init failed: %d\n", ret);
            return 0;
        }
    while(1){
        int64_t start_time = k_uptime_get();
        ret = adc_read_dt(&adc_channel, &sequence);
        if(ret < 0){
            printk("ADC read failed: %d\n", ret);
            return 0;
        }

        int64_t end_time = k_uptime_get();
        printk("Sequence duration: %lld ms\n", end_time - start_time);

        for(int i=0; i < SAMPLE_COUNT; ++i){
            int32_t mv = samples[i];

            ret = adc_raw_to_millivolts_dt(&adc_channel, &mv);
            if(ret < 0){
                printk("Could not convert sample[%d] to mV: %d\n", i, ret);
                continue;
            }
            printk("Sample[%d]: raw=%d, voltage=%d mV\n", i, samples[i], mv);
        }
    }

    return 0;
}
