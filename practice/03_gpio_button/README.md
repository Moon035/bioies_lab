# 03 - GPIO Button

## Objective

Read the nRF52840 DK onboard button using Zephyr GPIO and verify the
Device Tree mapping used by the application.

</br></br>

## 1. Inspect Board Device Tree

Before implementing the GPIO logic, I checked the nRF52840 DK board
definition to confirm how the onboard button is exposed to Zephyr.

```bash
grep -n -A 15 "aliases {" \
$ZEPHYR_BASE/boards/nordic/nrf52840dk/nrf52840dk_nrf52840.dts
```

![Check Device tree](../images/verifydts.png)

The board defines:

```text
sw0 = &button0;
```

I then inspected the corresponding button node:

```bash
grep -n -A 8 "button0" \
$ZEPHYR_BASE/boards/nordic/nrf52840dk/nrf52840dk_nrf52840.dts
```

The button is mapped to GPIO0, pin 11.

```text
sw0
 ↓
button0
 ↓
GPIO0, Pin 11
```

</br></br>

## 2. Implementation

The application references the board-defined alias instead of hardcoding
the GPIO pin.

```c
#define BUTTON0_NODE DT_ALIAS(sw0)

static const struct gpio_dt_spec button =
    GPIO_DT_SPEC_GET(BUTTON0_NODE, gpios);
```

The GPIO is configured as an input and periodically sampled.

```c
gpio_pin_configure_dt(&button, GPIO_INPUT);

while (1) {
    int state = gpio_pin_get_dt(&button);

    printk("Button state: %d\n", state);
    k_msleep(200);
}
```

</br></br>

## 3. Verify Generated Device Tree

After building the application, I inspected Zephyr's generated Device Tree
to confirm the final resolved configuration.

```bash
grep -n -A 15 "aliases {" \
build/03_gpio_button/zephyr/zephyr.dts
```

and:

```bash
grep -n -A 6 -B 2 "button_0" \
build/03_gpio_button/zephyr/zephyr.dts
```

The generated DTS confirmed:

```text
sw0 = &button0;
```

and:

```text
button0: button_0 {
    gpios = <&gpio0 0xb 0x11>;
};
```

This verified that the application alias resolves to the expected board GPIO
configuration after Zephyr processes the Device Tree sources.

</br></br>

## 4. Result

![Button Output](../images/02output.png)
