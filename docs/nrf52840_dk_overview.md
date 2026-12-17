# nRF52840 Overview

> **nRF52840** is a low-power wireless SoC built around a 64 MHz Arm Cortex-M4 processor with an integrated 2.4 GHz radio and a wide range of embedded peripherals.

<br>

## Core Hardware

| Component | Specification |
| --- | --- |
| **CPU** | Arm Cortex-M4 with FPU @ 64 MHz |
| **Flash** | 1 MB |
| **RAM** | 256 KB |
| **GPIO** | 48 pins |
| **Supply Voltage** | 1.7 V – 5.5 V |

<br>

---

<br>

## Wireless

### Bluetooth Low Energy

The nRF52840 includes a **2.4 GHz radio** with Bluetooth 5 support.

| BLE Data Rate | Mode |
| --- | --- |
| **2 Mbps** | High speed |
| **1 Mbps** | Standard |
| **500 kbps** | Long range |
| **125 kbps** | Long range |

The radio also supports **IEEE 802.15.4** and Nordic proprietary 2.4 GHz communication.

<br>

---

<br>

## Sensor & Peripheral Interfaces

### Analog Acquisition

| Feature | Capability |
| --- | --- |
| **SAADC** | 12-bit ADC |
| **Sampling Rate** | Up to 200 ksps |
| **Channels** | 8 configurable channels |
| **Gain** | Programmable |

### Digital Interfaces

| Interface | Typical Use |
| --- | --- |
| **I2C** | Digital sensors |
| **SPI** | High-speed sensors and peripherals |
| **UART** | Serial communication |
| **USB 2.0** | USB device communication |
| **I2S / PDM** | Digital audio devices |

<br>

---

<br>

## Hardware Acceleration

### EasyDMA

**EasyDMA** allows peripherals to transfer data directly between the peripheral and RAM without requiring the CPU to move every value manually.

```text
Peripheral
    │
    │ EasyDMA
    ▼
   RAM

   CPU
    └── Free to perform other work
