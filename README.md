# Stargazing Outlook Dashboard (CYD Edition)

A standalone, pocket-sized astronomy weather and celestial planning station built for the **ESP32-2432S028R ("Cheap Yellow Display" / CYD)**. 

No Raspberry Pi, Docker container, or home server required—the ESP32 connects directly to Wi-Fi, fetches live 7-day astronomical weather forecasts from Open-Meteo, computes local solar/lunar geometry and deep-sky target altitudes on-device, and serves a companion web dashboard at `http://stargazer.local`.

---

## Screenshots

| **7-Day Nightly Outlook & Dark-Hour Chart** | **Hemisphere-Aware Targets & Filter Tags** |
| :---: | :---: |
| ![Nightly Outlook Screen](screenshots/MainOutlook.jpg) | ![Targets Screen](screenshots/Targets.jpg) |
| **Upcoming Celestial Events** | **Settings** |
| ![Events Screen](screenshots/Events.jpg) | ![Settings Screen](screenshots/Settings.jpg) |

---

## Key Features

* **100% Standalone Architecture:** Runs entirely on an ESP32 (`ESP32-2432S028R`, 320×240 landscape ST7789 touchscreen) with non-volatile settings stored in NVS flash.
* **Dynamic Dark-Hour Cloud & Altitude Graph:** Automatically adjusts the hourly chart window between your exact local sunset and sunrise (expanding in winter, contracting in summer) with overlaid **Sun** and **Moon** altitude curves so you can spot dark, cloud-free imaging windows at a glance.
* **7-Day Nightly Forecast Scroller:** Step forward and backward (`<` / `>`) through the next 7 nights to inspect evening cloud cover, overnight lows, wind speed, moon phase/illumination, and rise/set times.
* **True Astronomical Darkness & Dew Spread Alerts:** Displays your local **Astronomical Twilight (`-18°` Sun)** window and calculates **Dew Point Spread** (`Temp - Dew Point`), flagging a **DEW RISK** warning when spread drops below `3.0°F` (`1.7°C`).
* **Location-Aware Target Catalog & Bortle Filtering:** Includes ~40 premier Northern and Southern Hemisphere targets tagged by observing gear (`Broadband`, `Narrowband`, `Bright / Bino`), filtered by your local horizon, Bortle class (`1–9`), and current Moon illumination, plus a **Prime Target Tonight** callout.
* **4 Color Themes & Instant Night Vision:** Choose between **Deep Space**, **Astro Amber**, **Emerald Scope**, and **Night Vision Red**, with optional **Auto-Night Mode** after sunset and an instant hardware override via the physical **`BOOT` (`GPIO 0`)** button.
* **Companion Web Dashboard & OTA Updates (`http://stargazer.local`):** View the full dashboard from any phone or computer on your network, customize coordinates/units/brightness, back up or restore your configuration as JSON, and install future `.bin` firmware updates over Wi-Fi via `/update`.

---

## Hardware Requirements

* **Board:** ESP32-2432S028R ("Cheap Yellow Display" / CYD — 2.8" 320×240 TFT with ST7789 driver and XPT2046 resistive touch)
* **Power & Flashing:** Standard Micro-USB or USB-C data cable (depending on board revision)

---

## Quick Start: One-Click Browser Install (No Coding Required)

You can flash the pre-compiled firmware directly from Google Chrome or Microsoft Edge using ESP Web Tools:

1. Plug your CYD into your computer via USB.
2. Open the **[Stargazing Outlook Dashboard Web Flasher](https://imsubton.github.io/Stargazing-Outlook-Dashboard/)** in Chrome or Edge.
3. Click **Install**, select your board's USB Serial/COM port, and wait ~30 seconds for flashing to complete.

*(If your serial port does not appear, install the standard CH340 USB-to-Serial driver for your operating system and refresh the page.)*

---

## First-Time Setup

1. **Connect to Wi-Fi:**
   * On first boot, the display starts a setup access point named **`Stargazing-Setup`**.
   * Connect to **`Stargazing-Setup`** from your phone or computer. A captive portal will open automatically (or browse to `http://192.168.4.1`).
   * Select your home Wi-Fi network, enter your password, and save.
2. **Set Your Observing Location & Preferences:**
   * Once connected to Wi-Fi, open **`http://stargazer.local`** (or the IP address shown on the CYD Settings screen) in your browser.
   * Enter your **Latitude**, **Longitude**, **UTC Offset**, and **Bortle Class (`1–9`)**.
   * Choose your preferred **Temperature/Wind Units (`°F` / `°C`)**, **Clock Format (`12-Hour` / `24-Hour`)**, **Color Theme**, **Backlight Brightness**, and **Auto-Night Mode** behavior, then click **Save Settings**.

---

## Using the Touchscreen & Controls

* **Bottom Navigation Tabs:** Tap to switch between **Outlook** (7-day weather & dark-hour graph), **Targets** (visible objects & peak transit times), **Events** (meteor showers & eclipses), and **Settings** (units, clock format, theme, brightness, IP info).
* **7-Day Scroller (`<` / `>`):** Tap the arrows in the Outlook header to preview upcoming nights (`Tonight` through `Day +6`).
* **Physical `BOOT` Button (`GPIO 0`):** Press the `BOOT` button on the back/side of the CYD at any time to immediately toggle **Night Vision Red** mode on or off without losing your night-adapted vision.

---

## Over-The-Air (OTA) Updates & Config Backup

* **Wi-Fi Firmware Updates:** Navigate to **`http://stargazer.local/update`** to upload a newer compiled `firmware.bin` file wirelessly without unplugging your display.
* **Backup & Restore:** Use the **Export / Import Config** controls on `http://stargazer.local` to save your coordinates, Bortle class, theme, and favorite targets to a JSON file before upgrading.

---

## Building From Source (PlatformIO)

If you want to customize the code or target catalog yourself:

1. Clone this repository and open the folder in **VS Code** with the **PlatformIO** extension installed.
2. Build the project (`Ctrl + Alt + B`). A post-build script (`scripts/merge_firmware.py`) automatically combines the bootloader, partition table (`min_spiffs.csv`), and application binary into a single flashable image at `0x0`.
3. Upload over USB (`Ctrl + Alt + U`).

---

## Credits & Data Sources

* Weather & solar twilight data powered by **[Open-Meteo](https://open-meteo.com/)** (free, open-access weather API—no API key required).
* Built with `TFT_eSPI`, `XPT2046_Touchscreen`, `ArduinoJson`, and `WiFiManager`.

## Development Note

This project was 100% vibe-coded with **Antigravity** (and battle-tested on real CYD hardware). Pull requests, bug reports, and remixes are always welcome!

## License

Dedicated to the public domain under the [CC0 1.0 Universal (CC0-1.0)](LICENSE) license.
