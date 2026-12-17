#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

/* Device Tree Mapping */
#define BUTTON0_NODE DT_ALIAS(sw0)
#define LED0_NODE DT_ALIAS(led0)

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);

/* Define stack size and priority for threads */
#define STACK_SIZE 1024
#define THREAD_A_PRIORITY 7
#define THREAD_B_PRIORITY 7

/* Thread A function */
/* Blink LED every 500ms */
void thread_a_entry(void *p1, void *p2, void *p3){
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    if(!gpio_is_ready_dt(&led)) return;

    gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    while(1){
        gpio_pin_toggle_dt(&led);
        printk("[Thread A] LED toggled.\n");

        k_msleep(500);
    }
}

/* Thread B function */
/* Read button state every 100ms */
void thread_b_entry(void *p1, void *p2, void * p3){
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    if(!gpio_is_ready_dt(&button)) return;

    gpio_pin_configure_dt(&button, GPIO_INPUT);

    while(1){
        int state = gpio_pin_get_dt(&button);

        if(state > 0)
            printk("[Thread B] Button pressed.\n");

        k_msleep(100);
    }
}

/* K_THREAD_DEFINE*/
K_THREAD_DEFINE(thread_a_id, STACK_SIZE, thread_a_entry, NULL, NULL, NULL, THREAD_A_PRIORITY, 0, 0);
K_THREAD_DEFINE(thread_b_id, STACK_SIZE, thread_b_entry, NULL, NULL, NULL, THREAD_B_PRIORITY, 0, 0);

int main(void){
    printk("=== 05 Threads Demo Started ===\n");

    while(1){
        printk("[Main Thread] System Alive Status Ok\n");
        k_msleep(2000);
    }

    return 0;
}
