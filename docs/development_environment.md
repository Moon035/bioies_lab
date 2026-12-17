# Development Environment

## nRF Connect SDK

**nRF Connect SDK (NCS)** is Nordic Semiconductor's SDK for developing low-power wireless applications on devices such as the nRF52840.

Built on **Zephyr RTOS**, it provides the drivers, libraries, development tools, and wireless connectivity needed to build the research firmware.

> **NCS → Zephyr → nRF52840**

<br>

### Key Repositories

| Repository | Purpose |
| --- | --- |
| **`sdk-nrf`** | Nordic-specific applications, libraries, samples, and drivers |
| **`sdk-zephyr`** | Nordic's version of Zephyr RTOS |
| **`sdk-nrfxlib`** | Nordic-specific libraries and binary components |

<br>

---

<br>

## West

**West** is the workspace management tool used by NCS.

The **`sdk-nrf`** repository contains **`west.yml`**, which defines the repositories and compatible versions that make up the SDK.

### Common Commands

```bash
west update   # Update SDK repositories
west build    # Build firmware
west flash    # Flash firmware to the board
```

<br>

---

<br>

## Development Setup

A Zephyr development environment requires several tools to **configure, compile, build, and flash** firmware.

### Main Tools

| Tool | Purpose |
| --- | --- |
| **Python** | Runs Zephyr development tools and scripts |
| **West** | Manages the workspace and build workflow |
| **CMake** | Configures the build system |
| **Zephyr SDK** | Provides the compiler and target toolchain |
| **Devicetree Compiler** | Processes hardware descriptions |

<br>

### Setup Flow

```text
Install Host Dependencies
          ↓
Create Python Environment
          ↓
Install West
          ↓
Get SDK / Source Code
          ↓
Install Python Dependencies
          ↓
Install Toolchain
          ↓
Build & Flash
```

> **Note:** This project uses **nRF Connect SDK** as the primary development environment. The standalone Zephyr setup may differ from the NCS setup.

For current installation commands and version requirements, refer to the official guide:

- [Zephyr Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)

<br>

---

<br>

## Build & Flash Workflow

```text
Application Code
      ↓
Configure
      ↓
Build
      ↓
Firmware Image
      ↓
Flash
      ↓
nRF52840 DK
```

Using West:

```bash
west build
west flash
```
