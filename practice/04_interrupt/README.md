# 04 - GPIO Interrupt

## Objective

Replace periodic button polling with an interrupt-driven GPIO implementation
using Zephyr's callback mechanism.

</br>

## Implementation

The button is referenced through the board-defined Device Tree alias:

```c
#define BUTTON0_NODE DT_ALIAS(sw0)

static const struct gpio_dt_spec button =
    GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);
```

Instead of repeatedly reading the GPIO state, an interrupt is configured for
the button:

```c
gpio_pin_interrupt_configure_dt(
    &button,
    GPIO_INT_EDGE_TO_ACTIVE
);
```

A GPIO callback is then registered:

```c
gpio_init_callback(
    &button_cb_data,
    button_pressed,
    BIT(button.pin)
);

gpio_add_callback(button.port, &button_cb_data);
```

When the configured GPIO edge occurs, Zephyr invokes the registered callback.

```text
Button Edge
    ↓
GPIO Interrupt
    ↓
Zephyr GPIO Driver
    ↓
Registered Callback
```

</br></br>

## Polling vs. Interrupt

The previous GPIO exercise periodically sampled the button:

```text
Application → Read GPIO → Sleep → Read GPIO → ...
```

The interrupt-driven implementation instead reacts only when the hardware
event occurs:

```text
Application running / sleeping
              ↑
              │
         GPIO interrupt
              │
         Button event
```

This provides the basis for event-driven firmware where hardware events can
trigger application work without continuously polling the peripheral.

</br></br>

## ISR / Callback Considerations

Interrupt callbacks should remain short because they execute in interrupt
context.

Time-consuming processing should generally be deferred to thread context
using mechanisms such as semaphores, message queues, or work queues.

This becomes important when interrupts are later combined with RTOS
synchronization and peripheral data acquisition.

</br></br>

## Result

Button events were successfully detected through GPIO interrupts and the
registered callback executed as expected.

<p>
    <img src="../images/04result.gif" width ="500" height="400">
</p>

</br></br>

## Key Takeaways

- GPIO interrupt configuration in Zephyr
- `gpio_callback` registration
- Event-driven GPIO handling
- Interrupt context vs. thread context
- Foundation for interrupt-to-thread synchronization
