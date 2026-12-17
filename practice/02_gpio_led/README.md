# 02 - GPIO Output

## Objective

Control the nRF52840 DK onboard LED through Zephyr's GPIO abstraction and inspect the compiled execution path using the debugger.

</br></br>

## Zephyr

### Device Tree Based GPIO

The LED is resolved through the board's Device Tree:

```c
#define LED0_NODE DT_ALIAS(led0)

static const struct gpio_dt_spec led =
    GPIO_DT_SPEC_GET(LED_NODE, gpios);
```

This keeps board-specific GPIO information outside the application logic.

</br></br>

### GPIO Abstraction

GPIO operations are performed through Zephyr's driver API rather than direct register access.

```c
gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
gpio_pin_set_dt(&led, 1);
```

</br></br>

## Debugging

The disassembly view was used to trace execution around GPIO operations and inspect:
- ARM instructions
- CPU registers
- Program counter
- FLASH contents

![GPIO Debugging](../images/gpio_led.png)

</br></br>

## Result

The onboard LED was successfully controlled through the Zephyr GPIO API.
