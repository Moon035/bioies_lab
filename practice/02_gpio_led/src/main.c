#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/printk.h>

#define LED0_NODE DT_ALIAS(led0)

static const struct gpio_dt_spec led =
    GPIO_DT_SPEC_GET(LED0_NODE, gpios);

int main(void)
{
    printk("=== GPIO TEST STARTED ===\n");

    if (!gpio_is_ready_dt(&led)) {
        printk("GPIO NOT READY\n");
        return 0;
    }

    printk("GPIO READY\n");

    int ret = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    printk("CONFIG RET = %d\n", ret);

    if (ret < 0) {
        return 0;
    }

    while (1) {
        printk("LED ON\n");
        gpio_pin_set_dt(&led, 1);
        k_msleep(5000);

        printk("LED OFF\n");
        gpio_pin_set_dt(&led, 0);
        k_msleep(5000);
    }
}
