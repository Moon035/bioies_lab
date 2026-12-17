#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

#define BUTTON0_NODE DT_ALIAS(sw0)
#define LED0_NODE DT_ALIAS(led0)

static const struct gpio_dt_spec button =
    GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);

static const struct gpio_dt_spec led =
    GPIO_DT_SPEC_GET(LED0_NODE, gpios);

static struct gpio_callback button_cb_data;


/* Define and Initialize Semaphore*/
    /* Initial Count: 0 - (if someone take it as soon as it starts, then wait) */
    /* Max Count: 1 - (Binary Semaphore)*/

K_SEM_DEFINE(button_sem, 0, 1);

#define STACK_SIZE 1024
#define WORKER_PRIORITY 5


/* ISR */
    /* No heavy & time-consuming task in ISR */
    /* Only send semaphore signal with k_sem_give() and leave */

void button_pressed_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins){
    k_sem_give(&button_sem);
}

/* Worker Thread */
    /* Sleep in k_sem_take() in usual, but wake up once ISR sends signal */

void worker_thread_entry(void *p1, void *p2, void *p3){
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
    printk("[Worker Thread] waiting for button interrupt\n");

    while(1){
        //sleep forever until it receives signal from semaphore
        if(k_sem_take(&button_sem, K_FOREVER) == 0){
            /* Tasks performed after it is waken up */
            printk("[Worker Thread] Semaphore received. Processing heavier task \n");
            gpio_pin_toggle_dt(&led);

            /* fake heavy task*/
            k_msleep(300);
            gpio_pin_toggle_dt(&led);
            printk("[Worker Thread] Task complete. Going back to sleep\n");
        }
    }
}

/* Generate Worker Thread */
K_THREAD_DEFINE(worker_thread_id, STACK_SIZE, worker_thread_entry, NULL, NULL, NULL, WORKER_PRIORITY, 0, 0);

int main(void){
    printk("=== 06 RTOS Sync (Semaphore) Demo Started === \n");

    if(!gpio_is_ready_dt(&button) || !gpio_is_ready_dt(&led)){
        printk("Error: GPIO device not ready\n");
        return 0;
    }

    gpio_pin_configure_dt(&button, GPIO_INPUT);
    gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);

    /* Configure button interrupt */
    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
    gpio_init_callback(&button_cb_data, button_pressed_isr, BIT(button.pin));
    gpio_add_callback(button.port, &button_cb_data);

    while(1){
        k_msleep(5000);
    }

    return 0;
}
