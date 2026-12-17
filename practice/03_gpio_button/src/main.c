#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

/* Get node identifiers from Devicetree aliases*/
#define BUTTON0_NODE DT_ALIAS(sw0)
#define LED0_NODE DT_ALIAS(led0)

/* Retrieve GPIO specifications (pin num, flags, controller) from Devicetree*/
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);

int main(void){
    /* Check if the GPIO is ready for use*/
    if(!gpio_is_ready_dt(&button) || !gpio_is_ready_dt(&led)){
        return 0;
    }

    /* Configure the button GPIO as an input*/
    gpio_pin_configure_dt(&button, GPIO_INPUT);

    /* Configure the led GPIO as an output, initialized to logically inactive (OFF)*/
    gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    int prev_state = 0;

    /* Main polling loop*/
    while(1){
        int cur_state = gpio_pin_get_dt(&button);

        if(prev_state == 0 && cur_state == 1){
            gpio_pin_toggle_dt(&led);
            printk("Button pressed. LED Toggled.\n");
        }

        prev_state = cur_state;
        k_msleep(50);
    }

    return 0;
}
