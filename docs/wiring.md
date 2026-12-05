# Wiring Guide – Baby ESP32D OS

## Pin Mapping (ESP32-D / HW-394)

| Component | Signal / Pin | ESP32 GPIO | Notes |
| :--- | :--- | :--- | :--- |
| OLED 0.96" (128x64) | `SDA` | `GPIO21` | I2C address `0x3C` |
| OLED 0.96" (128x64) | `SCL` | `GPIO22` | I2C address `0x3C` |
| OLED 0.96" (128x64) | `VCC` / `GND` | `3.3V` / `GND` | Dual-color: yellow top (`y=0..14`), blue main (`y=16..63`) |
| Button `UP` | Signal to `GND` | `GPIO25` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Button `DOWN` | Signal to `GND` | `GPIO26` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Button `LEFT` | Signal to `GND` | `GPIO27` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Button `RIGHT` | Signal to `GND` | `GPIO14` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Button `SELECT` | Signal to `GND` | `GPIO33` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Button `BACK` | Signal to `GND` | `GPIO18` | Internal `INPUT_PULLUP`, `35ms` debounce |
| Passive Buzzer | Signal (`+`) / `-` | `GPIO32` / `GND` | Driven via `tone()` / `noTone()` |

## Power Supply
- Standalone breadboard power module (`HW-131` / MB102 style) powered by a `9V` battery, supplying `5V` and `3.3V` to the circuit/MCU rail (common `GND` across all modules and buttons).
