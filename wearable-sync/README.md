# Synchronized ECG and PPG firmware

One ECG board and three optical pulse sensors record the same heartbeat at different sites. Each nRF52 board timestamps samples locally so Bluetooth delivery delays do not determine the timing of the recorded waveform.

I worked on sample timing, buffering, BLE transport and alignment with the Android recorder. In a five-minute bench test with a shared 1 Hz input, the three PPG channels differed from the ECG reference by about 3 ms on average. This measures synchronization under a common input. Physiological pulse arrival times and analog signal quality require separate tests.

## Source guide

- [ECG acquisition](nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ecg-v3-dev) handles ADS1292 data capture and device timing.
- [PPG acquisition](nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ppg-v3-dev) handles optical sample capture and session control. The three PPG boards share this code.
- [Shared firmware](bioies-common/firmware) manages device clocks, sample blocks, transmit queues and the BLE protocol.
- [PPG bench variant](nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ppg-v3-adc12-gain-half-test) uses a 12-bit ADC with gain 1/2. The separate ppg-adc12-diagnostic folder contains the adapter used by the host tests.
- [Android recorder](https://github.com/Moon035/ecg-ppg-monitor-android) receives, aligns and exports recordings.

## Development

Place the contents of Nordic nRF5 SDK 17.1.0 in the nRF5_SDK_17.1.0_ddde560 directory alongside Sejun. Open the appropriate project under pca10040/s132/ses in SEGGER Embedded Studio. The SDK and SoftDevice binaries are external dependencies. Check the board pin assignments and analog configuration before using the project with different hardware.

From this directory, run the host tests with Clang and Bash.

```sh
for test in bioies-common/tools/test_*.sh; do bash "$test" || exit 1; done
```

The tests exercise capture timing, buffering, driver startup, BLE transport and packet decoding with simulated inputs. They do not validate analog performance or clinical accuracy.

## Credits

Developed in the Bio-Integrated Electronics and Systems Lab at Wichita State University, building on the lab’s ECG and PPG firmware and Nordic examples. Original source notices apply. Research prototype for engineering evaluation.
