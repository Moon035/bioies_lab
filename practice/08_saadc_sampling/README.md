# 08 - SAADC Sampling

## Objective

Extend the basic SAADC example to acquire multiple analog samples at a fixed time interval using the Zephyr ADC API.

This practice introduces periodic ADC sampling and demonstrates how multiple measurements can be collected from a continuously changing analog signal.

<br>

## Sampling Architecture

In the previous SAADC practice, a single ADC conversion was performed.

```text
Analog Input
     │
     ▼
   SAADC
     │
     ▼
One Sample
```

However, sensor signals change continuously over time. To observe this change, the analog input must be sampled repeatedly.

```text
Analog Signal

Voltage
  │
  │      ╭──╮
  │   ╭──╯  ╰──╮
  │───╯        ╰────
  │
  └────────────────────► Time

       ↓   ↓   ↓   ↓   ↓

      S0  S1  S2  S3  S4
```

In this practice, the SAADC acquires **5 samples** with a **100 ms interval** between consecutive samples.

```text
t = 0 ms       → Sample 0
t = 100 ms     → Sample 1
t = 200 ms     → Sample 2
t = 300 ms     → Sample 3
t = 400 ms     → Sample 4
```

<br>

## Sample Buffer

Multiple ADC results require multiple memory locations.

Instead of using a single variable:

```c
int16_t sample;
```

an array is used:

```c
#define SAMPLE_COUNT 5

int16_t samples[SAMPLE_COUNT];
```

The array acts as a buffer capable of storing all five ADC results.

```text
RAM

samples[0]  [      ]
samples[1]  [      ]
samples[2]  [      ]
samples[3]  [      ]
samples[4]  [      ]
```

As conversions are performed, the results are stored sequentially in the buffer.

```text
RAM

samples[0]  [ 1821 ]
samples[1]  [ 1840 ]
samples[2]  [ 1853 ]
samples[3]  [ 1837 ]
samples[4]  [ 1819 ]
```

<br>

## ADC Sequence Options

Repeated sampling is configured using `adc_sequence_options`:

```c
const struct adc_sequence_options options = {
    .interval_us = 100000,
    .extra_samplings = SAMPLE_COUNT - 1,
};
```

Two important parameters are introduced here.

### `interval_us`

```c
.interval_us = 100000
```

defines the time interval between consecutive ADC samples in microseconds.

Since:

```text
100,000 µs = 100 ms = 0.1 s
```

the ADC acquires one sample every 100 ms.

The corresponding sampling frequency is:

```text
f = 1 / T

T = 0.1 s

f = 10 Hz
```

Therefore, this example samples the analog input at approximately **10 samples per second**.

<br>

### `extra_samplings`

```c
.extra_samplings = SAMPLE_COUNT - 1
```

specifies the number of additional conversions performed after the first ADC conversion.

For:

```c
#define SAMPLE_COUNT 5
```

the number of extra samples is:

```text
5 - 1 = 4
```

Therefore:

```text
Initial conversion     = 1
Extra conversions      = 4
                        ───
Total samples          = 5
```

This distinction is important because `extra_samplings` does not represent the total number of samples.

<br>

## ADC Sequence

The ADC sequence describes the destination buffer and the sampling options.

Conceptually:

```c
struct adc_sequence sequence = {
    .options = &options,
    .buffer = samples,
    .buffer_size = sizeof(samples),
};
```

The sequence connects three important pieces of information:

```text
Where should the samples go?
        │
        └──► samples[]

How much memory is available?
        │
        └──► sizeof(samples)

How should repeated sampling occur?
        │
        └──► options
             ├── interval_us
             └── extra_samplings
```

The remaining ADC parameters are initialized from the DeviceTree configuration.

<br>

## Performing the Sampling Sequence

The sampling operation is started with:

```c
ret = adc_read(adc_channel.dev, &sequence);
```

Unlike the previous basic example, this ADC request produces multiple samples.

The conceptual flow is:

```text
adc_read()
    │
    ▼
Sample 0
    │
 100 ms
    ▼
Sample 1
    │
 100 ms
    ▼
Sample 2
    │
 100 ms
    ▼
Sample 3
    │
 100 ms
    ▼
Sample 4
    │
    ▼
Sampling Complete
```

The resulting samples are stored sequentially in the `samples` array.

<br>

## Raw ADC Values and Voltage Conversion

Each element of the sample buffer initially contains a raw ADC value.

```text
samples[]

[ raw ]
[ raw ]
[ raw ]
[ raw ]
[ raw ]
```

Each raw value can then be converted into millivolts using:

```c
int32_t mv = samples[i];

adc_raw_to_millivolts_dt(&adc_channel, &mv);
```

This allows each sample to be represented as an actual measured voltage.

```text
Raw ADC Sample
      │
      │ ADC configuration
      │
      ▼
Voltage [mV]
```

The samples can then be printed individually:

```text
Sample 0: raw = ..., voltage = ... mV
Sample 1: raw = ..., voltage = ... mV
Sample 2: raw = ..., voltage = ... mV
Sample 3: raw = ..., voltage = ... mV
Sample 4: raw = ..., voltage = ... mV
```

<br>

## Sampling Period vs. Sampling Frequency

The sampling period describes the amount of time between two samples.

For this practice:

```text
Sampling Period T = 100 ms
```

The sampling frequency describes how many samples are taken per second.

The relationship is:

```text
f_s = 1 / T
```

Therefore:

```text
T = 100 ms
  = 0.1 s

f_s = 1 / 0.1
    = 10 Hz
```

So the ADC is configured to acquire approximately:

```text
10 samples / second
```

Understanding the sampling frequency becomes important when measuring real sensor signals, because the sampling rate must be high enough to capture the changes in the original analog signal.

<br>

## Program Flow

The overall execution flow is:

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
Create samples[]
  │
  ▼
Configure adc_sequence_options
  │
  ├── interval = 100 ms
  │
  └── extra samples = 4
  │
  ▼
Configure adc_sequence
  │
  ▼
adc_read()
  │
  ▼
SAADC Sampling
  │
  ├── Sample 0
  ├── Sample 1
  ├── Sample 2
  ├── Sample 3
  └── Sample 4
  │
  ▼
Samples stored in RAM
  │
  ▼
Convert raw values to mV
  │
  ▼
Print results
```

<br>

## Key APIs and Structures

| API / Structure              | Purpose                                                    |
| ---------------------------- | ---------------------------------------------------------- |
| `adc_dt_spec`                | Stores ADC configuration obtained from DeviceTree          |
| `adc_sequence`               | Describes an ADC conversion request and destination buffer |
| `adc_sequence_options`       | Configures repeated sampling behavior                      |
| `interval_us`                | Defines the interval between consecutive samples           |
| `extra_samplings`            | Defines additional conversions after the first sample      |
| `adc_read()`                 | Starts the ADC sampling sequence                           |
| `adc_raw_to_millivolts_dt()` | Converts a raw ADC sample into millivolts                  |

<br>

## What I Learned

This practice extended a single ADC conversion into a sequence of measurements over time.

The key difference between the previous practice and this one is:

```text
07 SAADC Basic

Analog Input
     ↓
   SAADC
     ↓
One Sample
```

versus:

```text
08 SAADC Sampling

Analog Input
     ↓
   SAADC
     ↓
Sample
     ↓
Delay
     ↓
Sample
     ↓
Delay
     ↓
Sample
     ↓
...
```

The main concepts introduced were:

* A continuously changing analog signal must be sampled repeatedly.
* `interval_us` determines the time between samples.
* The sampling period determines the sampling frequency.
* `extra_samplings` specifies additional conversions after the initial sample.
* Multiple ADC results require a buffer large enough to hold all samples.
* Raw ADC samples can be converted into physical voltage values in millivolts.

This sampling process is a fundamental step toward acquiring continuous biosensor signals.

The next practice extends this concept further by focusing on **buffered ADC acquisition**, which is important for handling larger streams of sensor data efficiently.

```text
Analog Sensor
      ↓
    SAADC
      ↓
Periodic Sampling
      ↓
Sample Buffer
      ↓
Processing / BLE
```
