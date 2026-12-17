void nrf_gpio_pin_clear(unsigned pin);
void nrf_gpio_pin_set(unsigned pin);
unsigned nrf_gpio_pin_read(unsigned pin);
static inline void nrf_gpio_cfg_output(unsigned pin) { (void)pin; }
