# Zephyr RTOS

> **Zephyr** is an open-source real-time operating system (RTOS) designed for embedded and resource-constrained devices.

<br>

## Overview

Instead of managing the entire application directly with a single program loop, Zephyr provides tools for:

> **Task Scheduling** · **Communication** · **Synchronization** · **Hardware Management** · **Timing**

<br>

---

<br>

## Core Features

### Task Management

| Feature | Purpose |
| --- | --- |
| **Threads** | Run independent tasks |
| **Scheduler** | Decide when each thread runs |
| **Semaphores** | Signal events between tasks |
| **Mutexes** | Protect shared resources |
| **Message Queues** | Transfer data between tasks |

### System Management

| Feature | Purpose |
| --- | --- |
| **Memory Protection** | Control access to memory |
| **Filesystem** | Store and organize files |
| **Networking** | Support network communication |
| **Shell** | Interact with and debug the system |
| **NVS** | Store data that survives power loss |
| **Power Management** | Reduce power consumption |

> **Zephyr is modular, so only the features required by an application need to be enabled.**

<br>

---

<br>

## Devicetree

**Devicetree** describes the hardware available to a Zephyr application separately from the application code.

### Hardware Description

| Hardware | Example Info |
| --- | --- |
| **GPIO** | Pin numbers and configuration |
| **ADC** | ADC channels and inputs |
| **I2C / SPI** | Connected devices and bus settings |
| **Sensors** | Device type and connection |
| **Peripherals** | Whether a hardware peripheral is enabled |

<br>

---

<br>

## Real-Time Operation

A real-time system aims to respond to events within predictable timing constraints.

For a sensor system, different operations may need to occur at different times:

```text
┌─────────────────┐
│  Sample Sensor  │
└────────┬────────┘
         ↓
┌─────────────────┐
│  Process Data   │
└────────┬────────┘
         ↓
┌─────────────────┐
│  Transmit Data  │
└─────────────────┘
```

<br>

---

<br>
<br>
<br>

---

## Resources

- [Zephyr Samples](https://docs.zephyrproject.org/latest/samples/index.html) — Official example applications for exploring Zephyr features and APIs.

