<<<<<<< HEAD
# Stargazing Outlook Dashboard

Standalone PlatformIO firmware for the ESP32 Cheap Yellow Display
(ESP32-2432S028R, 320x240 ST7789 TFT, XPT2046 touch). Weather comes directly
from Open-Meteo; astronomy calculations run on the device.

## Build and flash

Open this directory in VS Code with the PlatformIO extension, then run **Build**
and **Upload** for `esp32-2432s028r`. The project targets the pioarduino ESP32
Arduino platform because it provides the current ESP32 Arduino core.

### Browser flashing via ESP Web Tools

Every PlatformIO build automatically runs `scripts/merge_firmware.py` to combine
`bootloader.bin` (`0x1000`), `partitions.bin` (`0x8000`), `boot_app0.bin`
(`0xe000`), and `firmware.bin` (`0x10000`) into a single `0x0` image at
`web-flasher/stargazer-cyd.bin`.

To distribute the browser installer, host the `web-flasher/` directory over
HTTPS (for example via GitHub Pages) or test locally on `http://localhost` in
Chrome/Edge. End users can flash directly from `web-flasher/index.html` without
installing PlatformIO.

## First boot and settings

1. **Wi-Fi setup:** On first boot (or when tapping **Change Wi-Fi** in Settings / holding BOOT for 3 seconds), the display creates a `Stargazing-Setup` Wi-Fi access point (`192.168.4.1`) using WiFiManager to configure your Wi-Fi SSID and password only.
2. **Live web dashboard, location, sky, backup & OTA:** Once connected to Wi-Fi, the ESP32 starts mDNS (`stargazer.local`) and a port-80 web server. Open `http://stargazer.local` (or the device's LAN IP shown on Settings) in any browser to view the auto-refreshing live Stargazing Dashboard (`/api/status`) — including True Dark (`-18°`) twilight times, Dew Risk warnings, Prime Target Tonight, Sun/Moon altitude overlays, and Bortle/Moon-aware target recommendations — or open the Settings tab to update Latitude, Longitude, UTC offset, Bortle class (1–9), units (°F/mph or °C/km/h), 12h/24h format, color theme, PWM backlight brightness (15–100%), Auto-Night Vision (sunset–sunrise), JSON config backup/restore (`/api/config/export` & `/api/config/import`), and browser OTA firmware updates (`/update`). Units, time format, Bortle class, brightness, Auto-Night Vision, and themes can also be toggled directly on the CYD Settings tab.

An optional events file should contain an array of future entries:

```json
{
  "events": [
    { "name": "Comet example", "date": "2027-01-15T00:00:00Z" }
  ]
}
```

Only the nearest future event is displayed. The URL must be HTTPS and use this schema.

## Screens and controls

- Tap the bottom navigation to switch between Outlook, Targets, Events, and
  Settings.
- On Outlook, tap `<` and `>` to step through the 7-day nightly forecast
  (Tonight through Day +6), tap the date pill to jump back to Tonight, and tap
  any cloud cover bar to inspect that hour's stats.
- Tap the star on a target to toggle its favorite. Favorites rotate every
  15 seconds while the Targets screen is open.
- Tap the left/right arrows on Targets to browse the catalog.
- Tap the sides of Events to page through the built-in shower and eclipse list.
- Press the BOOT button (GPIO 0) briefly to toggle dim red-light night vision,
  or hold it for 3 seconds to open the `Stargazing-Setup` Wi-Fi/location portal.

## Display and touch

TFT_eSPI is configured in `platformio.ini` for the common CYD display wiring:
ST7789 (BGR color order) MOSI 13, SCLK 14, MISO 12, TFT CS 15, DC 2, and
backlight 21. XPT2046 touch runs via `XPT2046_Touchscreen` on a separate SPI
bus (CLK 25, MISO 39, MOSI 32, CS 33, IRQ 36). Touch mapping bounds are board
dependent; adjust `kTouchRawXMin`/`kTouchRawXMax` and
`kTouchRawYMin`/`kTouchRawYMax` in `src/ui_screens.cpp` if taps do not align
with the UI. The screen is rendered in landscape using rotation 1.

## Network and memory behavior

Weather is requested from Open-Meteo over HTTP every 30 minutes (and immediately
after Wi-Fi connects, when location is saved, or when **Refresh Now** is tapped)
with only one network fetch performed at a time. A configured events URL is
fetched separately while the Events screen is active; no API key or external
backend is required.

The catalog contains 40 targets (35 premier Northern and Southern deep-sky
objects plus five naked-eye planets) and automatically filters out objects whose
peak altitude tonight stays below 15° at your saved latitude. Upcoming meteor
showers and eclipses include regional visibility tags indicating whether each
event is visible from your saved coordinates. Local sidereal time, altitude,
transit, moon phase, and illumination are calculated locally.
=======
# Stargazing-Outlook-Dashboard
Using a Cheap Yellow Display to show a dashboard for Stargazing opportunities.
>>>>>>> 05c9d87b04754c1254dc4c7f6a9a63726e12673d
