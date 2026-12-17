# 07 - SAADC Basic

## Objective

Read an analog voltage using the nRF52840 SAADC through the Zephyr ADC API and convert the raw ADC sample into a voltage value.


<br>

## SAADC Architecture

The nRF52840 includes a Successive Approximation Analog-to-Digital Converter (SAADC), which converts an analog input voltage into a digital value that can be processed by firmware.

```text
[ Analog Input ]
       │
       ▼
[ nRF52840 SAADC ]
       │
       │ Analog-to-Digital Conversion
       ▼
[ Raw ADC Sample ]
       │
       │ adc_raw_to_millivolts_dt()
       ▼
[ Voltage in mV ]
       │
       ▼
[ printk() Output ]
```

The SAADC is the hardware peripheral responsible for the actual analog-to-digital conversion.

Zephyr provides a higher-level ADC API that allows the application to configure and access the SAADC without directly manipulating the peripheral registers.

<br>

## DeviceTree ADC Configuration

The ADC channel is obtained from the `zephyr,user` DeviceTree node:

```c
#define ADC_NODE DT_PATH(zephyr_user)

static const struct adc_dt_spec adc_channel =
    ADC_DT_SPEC_GET_BY_IDX(ADC_NODE, 0);
```

`ADC_DT_SPEC_GET_BY_IDX()` creates an `adc_dt_spec` structure containing the information required to use the ADC channel, including the ADC device, channel number, resolution, gain, and reference configuration defined in DeviceTree.

This separates the hardware configuration from the application logic.

<br>

## ADC Initialization

Before performing a conversion, the application first checks whether the ADC device is ready:

```c
if (!adc_is_ready_dt(&adc_channel)) {
    printk("ADC device is not ready\n");
    return 0;
}
```

The ADC channel is then configured using:

```c
int ret = adc_channel_setup_dt(&adc_channel);

if (ret < 0) {
    printk("ADC channel setup failed: %d\n", ret);
    return 0;
}
```

`adc_channel_setup_dt()` applies the channel configuration defined by the DeviceTree ADC specification to the SAADC peripheral.

<br>

## ADC Sequence

Zephyr uses an `adc_sequence` structure to describe where the converted sample should be stored and how the conversion should be performed.

```c
int16_t sample;

struct adc_sequence sequence = {
    .buffer = &sample,
    .buffer_size = sizeof(sample),
};
```

The buffer points to the memory location where the ADC result will be stored.

The remaining ADC sequence parameters can be initialized from the DeviceTree configuration:

```c
adc_sequence_init_dt(&adc_channel, &sequence);
```

Conceptually, the operation is:

```text
SAADC Conversion
      │
      ▼
 Digital Sample
      │
      ▼
   sample
   (RAM)
```

<br>

## Reading the Analog Input

A single ADC conversion is triggered with:

```c
ret = adc_read(adc_channel.dev, &sequence);
```

After the conversion completes, `sample` contains the raw ADC result:

```text
Analog Voltage
      │
      ▼
    SAADC
      │
      ▼
 Raw ADC Value
      │
      ▼
 int16_t sample
```

The raw value itself is not yet expressed in volts or millivolts. Its meaning depends on the configured ADC resolution, gain, and reference voltage.

<br>

## Converting the Raw Value to Millivolts

The raw ADC result can be converted into millivolts using the ADC configuration stored in `adc_channel`:

```c
int32_t mv = sample;

ret = adc_raw_to_millivolts_dt(&adc_channel, &mv);
```

The conversion can then be viewed as:

```text
Raw ADC Sample
      │
      │ gain
      │ reference
      │ resolution
      ▼
Voltage [mV]
```

This allows the firmware to work with a physically meaningful voltage rather than only the ADC's raw digital representation.

<br>

## Program Flow

The overall execution flow of this practice is:

```text
main()
  │
  ▼
Check ADC device
adc_is_ready_dt()
  │
  ▼
Configure ADC channel
adc_channel_setup_dt()
  │
  ▼
Create sample buffer
  │
  ▼
Configure adc_sequence
  │
  ▼
adc_read()
  │
  ▼
SAADC performs conversion
  │
  ▼
Raw sample stored in RAM
  │
  ▼
adc_raw_to_millivolts_dt()
  │
  ▼
Print raw value and voltage
```

<br>

## Key APIs

| API                          | Purpose                                      |
| ---------------------------- | -------------------------------------------- |
| `ADC_DT_SPEC_GET_BY_IDX()`   | Retrieves ADC configuration from DeviceTree  |
| `adc_is_ready_dt()`          | Checks whether the ADC device is ready       |
| `adc_channel_setup_dt()`     | Configures the ADC channel                   |
| `adc_sequence_init_dt()`     | Initializes the ADC sequence from DeviceTree |
| `adc_read()`                 | Performs the ADC conversion                  |
| `adc_raw_to_millivolts_dt()` | Converts a raw ADC value to millivolts       |
| `printk()`                   | Prints the measured result to the console    |

<br>

## What I Learned

This practice introduced the basic analog acquisition path on the nRF52840:

```text
Analog Signal
     ↓
SAADC
     ↓
Digital Sample
     ↓
RAM
     ↓
Firmware
```

The SAADC performs the actual analog-to-digital conversion, while Zephyr's ADC API provides a hardware abstraction for configuring the ADC and requesting conversions.

A single ADC reading is sufficient for measuring a static voltage, but continuously changing sensor signals require repeated sampling.

The next practices extend this basic structure to:

```text
07 SAADC Basic
      ↓
Single ADC conversion

08 SAADC Sampling
      ↓
Repeated measurements over time

09 SAADC Buffer
      ↓
Multiple samples stored efficiently in memory
```

These concepts form the foundation for acquiring continuous biosensor signals before processing or transmitting the data over BLE.
