# Baby ESP32D OS

A compact, standalone menu and mini-app firmware for an ESP32D microcontroller with a 6-button input interface, a 128x64 dual-color (yellow/blue) OLED display, and a passive buzzer.

## Hardware
- **MCU:** ESP32-D (`HW-394`)
- **Display:** 0.96" OLED (`128x64`, I2C `0x3C`, `SDA = GPIO21`, `SCL = GPIO22`)
- **Buttons (`INPUT_PULLUP` to GND, `35ms` debounce):**
  - `UP`: `GPIO25`
  - `DOWN`: `GPIO26`
  - `LEFT`: `GPIO27`
  - `RIGHT`: `GPIO14`
  - `SELECT`: `GPIO33`
  - `BACK`: `GPIO18`
- **Buzzer:** Passive buzzer on `GPIO32`
- **Power:** Standalone battery power via breadboard power module (`HW-131` / `9V`)

## Features
- **Scrollable Main Menu** with scroll indicator
- **Games:** *Snake* (`4x4` cells) and *Catch* (basket + falling items)
- **Clock:** *RTC Clock* (adjustable), *Stopwatch*, and *Timer* with buzzer alarm
- **Utilities:** *Pad Test*, *Button Map* (layout & pin view), *Beep Synth*, and *Sys Info*

```text
baby-esp32d-os/
├── src/
│   └── baby_esp32d_os.ino
├── docs/
│   └── wiring.md
├── .gitignore
└── README.md
```

---

For more inquiries, please contact me via LinkedIn: https://www.linkedin.com/in/phuc-phan-473995388/ or via Email: thienphuc.phan@outlook.com
