#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/sys/printk.h>

#define ADC_NODE DT_PATH(zephyr_user)

static const struct adc_dt_spec adc_channel =
    ADC_DT_SPEC_GET_BY_IDX(ADC_NODE, 0);


int main(void){
    if(!adc_is_ready_dt(&adc_channel)){
        printk("ADC device is not ready\n");
        return 0;
    }

    int ret = adc_channel_setup_dt(&adc_channel);
    if(ret < 0){
        printk("ADC channel setup failed %d\n", ret);
        return 0;
    }

    int16_t sample;
    struct adc_sequence sequence = {
    .buffer = &sample,
    .buffer_size = sizeof(sample),
    };

    ret = adc_sequence_init_dt(&adc_channel, &sequence);
    if(ret < 0){
        printk("ADC sequence init failed: %d\n", ret);
        return 0;
    }

    ret = adc_read_dt(&adc_channel, &sequence);
    if(ret < 0){
        printk("ADC read failed: %d\n", ret);
        return 0;
    }

    printk("ADC raw value: %d\n", sample);

    int32_t mv = sample;
    ret = adc_raw_to_millivolts_dt(&adc_channel, &mv);
    if(ret < 0){
        printk("Could not convert raw value to mV: %d\n", ret);
        return 0;
    }
    printk("ADC voltage: %d mV\n", mv);

    return 0;
}
