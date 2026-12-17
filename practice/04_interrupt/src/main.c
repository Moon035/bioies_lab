#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

#define BUTTON0_NODE DT_ALIAS(sw0)
#define LED0_NODE DT_ALIAS(led0)

static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);

/* Struct for interrupt handler */
static struct gpio_callback button_cb_data;

/* ISR (Interrupt Service Routine) Callback function */
void button_pressed(const struct device *dev, struct gpio_callback *cb, uint32_t pins){
    gpio_pin_toggle_dt(&led);
    printk("Interrupt Triggered.\n");
}

int main(void){
    int ret;

    /* check device initialization */
    if(!gpio_is_ready_dt(&button) || !gpio_is_ready_dt(&led)){
        printk("Error: GPIO device not ready \n");
        return 0;
    }

    /* Configure GPIO pin direction */
    ret = gpio_pin_configure_dt(&button, GPIO_INPUT);
    if(ret < 0) return 0;

    ret = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
    if(ret < 0) return 0;

    /* Configure interrupt condition */
    ret = gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
    if(ret < 0){
        printk("Error: Failed to configure interrupt\n");
        return 0;
    }

    gpio_init_callback(&button_cb_data, button_pressed, BIT(button.pin));

    gpio_add_callback(button.port, &button_cb_data);

    while(1){
        k_sleep(K_FOREVER);
    }

    return 0;
}
