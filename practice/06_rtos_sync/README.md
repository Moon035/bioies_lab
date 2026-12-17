# 06 - RTOS Synchronization (Semaphore)

## Objective

Defer longer or non-deterministic processing from GPIO interrupt context to
a worker thread using a Zephyr binary semaphore.

</br>

## Synchronization Architecture

The application handles asynchronous hardware events by separating
time-critical interrupt handling from heavier workload execution.

```text
[ GPIO Interrupt (SW0) ]
          │
          ▼
 button_pressed_isr()
          │
      k_sem_give()
          │
          ▼
 [ Binary Semaphore ]
          │
      k_sem_take()
          │
          ▼
 worker_thread_entry()
          │
          ▼
 [ LED Toggle + 300 ms Delay ]
```

Operations such as delays, logging, or heavier processing should generally
not be performed directly inside an ISR.

By signaling a worker thread through a semaphore, the interrupt handler can
remain short while the longer operation executes in thread context.

</br></br>

## Semaphore Definition

A binary semaphore was statically defined with an initial count of `0` and
a maximum count of `1`:

```c
K_SEM_DEFINE(button_sem, 0, 1);
```

</br>

The ISR signals the semaphore when the button interrupt occurs:

```c
void button_pressed_isr(const struct device *dev,
                        struct gpio_callback *cb,
                        uint32_t pins)
{
    k_sem_give(&button_sem);
}
```

The worker thread blocks until the semaphore becomes available:

</br>

```c
void worker_thread_entry(void *p1, void *p2, void *p3)
{
    while (1) {
        if (k_sem_take(&button_sem, K_FOREVER) == 0) {
            gpio_pin_toggle_dt(&led);
            k_msleep(300);
            gpio_pin_toggle_dt(&led);
        }
    }
}
```

Passing `K_FOREVER` blocks the worker thread until the semaphore is signaled.
While blocked, the thread is not runnable and does not consume CPU time.

</br></br>

## Semaphore vs. Mutex

| Feature | Binary Semaphore | Mutex |
|---|---|---|
| Primary Use | Event signaling / synchronization | Mutual exclusion |
| Ownership | No ownership | Owned by the locking thread |
| ISR Use | `k_sem_give()` can be used from ISR context | Not intended for ISR context |
| Typical Use | GPIO event, ADC completion, UART RX event | Shared I2C/SPI bus, shared data structure |

A semaphore is appropriate here because the ISR only needs to notify the
worker thread that an event occurred. No shared resource ownership is required.

</br></br>

## Result

The worker thread remained blocked until the button interrupt signaled the
semaphore.

When `SW0` was pressed, the ISR released the semaphore and the worker thread
executed the LED toggle and delay in thread context.

![Semaphore Result](images/semaphore_result.png)

## Key Takeaways

- ISR-to-thread synchronization using `k_sem_give()` / `k_sem_take()`
- Binary semaphore for event signaling
- Blocking a worker thread with `K_FOREVER`
- Keeping ISR execution short
- Difference between semaphore signaling and mutex ownership
