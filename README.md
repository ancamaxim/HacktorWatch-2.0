# Hacktor Watch

A DIY smartwatch built on **Zephyr RTOS**, running on an **ESP32-S3** module, featuring a round display, IMU-based step tracking, haptic feedback, battery monitoring, and BLE weather sync.

---

## Table of Contents

- [Overview](#overview)
- [Hardware](#hardware)
- [Features](#features)
- [Project Structure](#project-structure)
- [Requirements](#requirements)
- [Build & Flash](#build--flash)
- [Weather Sync](#weather-sync)
- [UART Shell](#uart-shell)
- [License](#license)

---

## Overview

Hacktor Watch is an open-source smartwatch running on **Zephyr RTOS**. It renders an analog watch face using LVGL, tracks steps/calories/distance, monitors battery level, and receives weather data from a companion device over BLE.

![Hacktor Watch](images/my_hacktor.jpg)
![Hacktor Watch - alternate view](images/my_hacktor2.jpg)

---

## Hardware

| Component | Role |
|---|---|
| **ESP32-S3 DevKitC** | Main microcontroller (dual-core, Wi-Fi + BLE) |
| **GC9A01** | Round 240×240 px display, connected via SPI3 |
| **CST816S** | Capacitive touch controller (I2C, address 0x15) |
| **LSM6DSL** | 6-axis IMU: accelerometer + gyroscope (I2C, address 0x6A) |
| **MAX17048** | LiPo fuel gauge (I2C, address 0x36) |
| **DRV2605 (LRA)** | Haptic motor driver (I2C, address 0x5A) |

### GPIO Pinout

| Signal | GPIO |
|---|---|
| LCD DC | GPIO5 |
| LCD RESET | GPIO3 |
| LCD CS | GPIO4 |
| LCD Backlight | GPIO7 |
| LCD Power Enable | GPIO18 |
| SPI SCLK | GPIO12 |
| SPI MOSI | GPIO11 |
| SPI MISO | GPIO13 |
| I2C SDA (Touch / IMU / Battery / Haptic) | GPIO8 |
| I2C SCL | GPIO9 |
| Touch IRQ | GPIO1 |
| Touch RST | GPIO2 |
| IMU IRQ | GPIO17 |

---

## Features

- **Analog watch face** — hour, minute, and second hands drawn with LVGL, tick marks and hour numerals
- **Step counter** — step count, distance (m), and calories burned, computed from LSM6DSL accelerometer data
- **Battery monitor** — state-of-charge (%) with a color-coded graphical indicator (green / yellow / red)
- **Weather display** — condition and temperature received over BLE from a companion device
- **Haptic feedback** — vibration motor via DRV2605
- **Auto sleep/wake** — display turns off after 10 seconds of inactivity; a tap wakes it back up
- **UART shell** — interactive command interface over USB serial

---

## Project Structure

```
hacktor/
├── CMakeLists.txt          # CMake / Zephyr build configuration
├── prj.conf                # Kconfig: drivers, LVGL, BLE, shell
├── app.overlay             # Device Tree overlay (hardware mapping)
├── build.sh                # Build and flash helper script
├── src/
│   ├── main.c              # Entry point: initialisation and startup
│   ├── panel.c / panel.h   # Display management, touch handling, main loop
│   ├── ui.c / ui.h         # LVGL watch face and UI update logic
│   ├── imu.c / imu.h       # LSM6DSL driver (accelerometer + gyroscope)
│   ├── stepcount.c / stepcount.h  # Step counting algorithm
│   ├── battery.c / battery.h      # Battery level reading (MAX17048)
│   ├── haptics.c / haptics.h      # Haptic motor control (DRV2605)
│   └── weather.c / weather.h      # BLE server for weather data
├── tools/
│   └── push_weather.py     # Python script for BLE weather sync
├── images/
│   ├── my_hacktor.jpg
│   └── my_hacktor2.jpg
└── LICENSE
```

---

## Requirements

- [Zephyr SDK](https://docs.zephyrproject.org/latest/develop/getting_started/index.html) installed with `ZEPHYR_BASE` set (or a `../zephyr` directory next to the project)
- `west`, `cmake`, `ninja`
- `esptool` (for flashing to ESP32-S3)
- Python 3 with `bleak` and `requests` packages (for `push_weather.py`)

---

## Build & Flash

```bash
# Standard build
./build.sh

# Clean build (removes the build directory first)
./build.sh --pristine

# Build and flash to device
./build.sh --flash --port /dev/ttyUSB0

# Build and flash with full chip erase
./build.sh --flash --port /dev/ttyUSB0 --erase

# Show all options
./build.sh --help
```

### Environment Variables

| Variable | Description | Default |
|---|---|---|
| `BOARD` | Zephyr board target | `esp32s3_devkitc/esp32s3/procpu` |
| `BUILD_DIR` | Build output directory | `./build` |
| `ZEPHYR_BASE` | Path to Zephyr | Auto-detected from `../zephyr` |
| `FLASH_PORT` | Serial port for flashing | — |
| `FLASH_BAUD` | Baud rate for flashing | — |

---

## Weather Sync

The watch exposes a BLE service with custom UUIDs. The `tools/push_weather.py` script scans for the device, fetches weather data from [wttr.in](https://wttr.in), and pushes it over BLE.

```bash
# Install dependencies
pip install bleak requests

# Basic usage (location auto-detected via IP)
python tools/push_weather.py

# Specify a city
python tools/push_weather.py --city London

# Continuous updates every 30 minutes
python tools/push_weather.py --city London --loop 30

# Send raw data (skip wttr.in)
python tools/push_weather.py --data "22 Sunny"

# Connect to a known device (skip BLE scan)
python tools/push_weather.py --address AA:BB:CC:DD:EE:FF
```

The watch advertises as **`Hacktor Watch AM`**.

---

## UART Shell

The watch exposes an interactive shell over USB serial at **115200 baud** (prompt: `hacktor:~$`).

| Command | Description |
|---|---|
| `time_set <hour> <minute>` | Set the time displayed on the watch face |
| `app` | Print current display orientation and touch state |

Example:
```
hacktor:~$ time_set 14 30
Time set to 14:30
```

---

## License

This project is distributed under the license included in the [LICENSE](LICENSE) file.
