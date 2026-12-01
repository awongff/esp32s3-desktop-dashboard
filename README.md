# SpotifyDesk — ESP32-S3 Touch Desk Dashboard

A sleek, always-on smart desk dashboard built for the **Guition JC4827W543C** (ESP32-S3, 4.3" 480×272 IPS Capacitive Touch) using **PlatformIO**, **Arduino_GFX**, and **LVGL 8.4**.

Designed around a warm Midnight Ink dark UI with **Spotify Green** accents, dual-core FreeRTOS networking.

---

## Features

### Phone-Style Persistent Header
* **Sliding Clock & Date**: Smoothly alternates between current time (`12h`/`24h`) and date every 5 seconds.
* **Live Market Ticker**: Tracks **Gold (`AU`)**, **NASDAQ (`NDQ`)**, and **ASX 200 (`ASX`)** with directional arrows and `%` change (alternating `NDQ ↔ ASX`).
* **Weather & Wi-Fi**: Live condition, temperature, and 4-bar Wi-Fi signal strength indicator.
* **Quick Setup Access**: Tap the header anytime to view the device's local Web Setup IP.

### 1. Clock & Weather (Home Screen)
* **Large 48px Clock** with AM/PM, full date, and **Sunrise / Sunset** times.
* **Live Weather** with custom vector weather icons, **Feels Like**, **Humidity**, and **High/Low**.
* **5-Day Forecast Modal**: Tap the weather area to open a 5-day forecast with rain probability, wind speed, and sunrise/sunset.
* **Burn-in / Retention Protection**: Subtle ±2px pixel-shift orbiting every minute, daytime idle dimming, and automatic **Night Mode** after sunset.

<p align="center">
  <img src="images/home_scrn.jpg" alt="home screen" width="300">
  <img src="images/weather_fc.jpg" alt="5-day forecast" width="300">
</p>

### 2. Spotify Player
* **Auto-Switch**: Automatically switches to Spotify when playback starts, and reverts to Clock after inactivity/pause (or tap Clock to peek for 10s, resetting on touch).
* **180×180 Album Art** with smooth rounded corners (PSRAM JPEG decoding).
* **Live Synced Lyrics**: Fetches `.lrc` timestamps from `lrclib.net` once per track and displays the active lyric line in real time.
* **Controls**: Play/Pause, Next, Previous, **Shuffle** (with **Smart Shuffle** indicator), and live 4-bar green equaliser.
* **Volume Control**: Tap the volume pill for a frosted modal with **`-5%` / `+5%`** steps, **Mute/Unmute** toggle (turns red when muted), 6s auto-close, and automatic detection of device-locked volume.
* **Rate-Limit Protection**: Respects Spotify's `Retry-After` header on `429` responses with a live on-screen cooldown countdown.

<p align="center">
  <img src="images/music.jpg" alt="spotify player screen" width="300">
</p>

### 3. Live Flight Radar (`adsb.fi`)
* **Classic Green Radar Scope** with concentric range rings, `N/E/S/W` compass markers, and a subtle phosphor-ghosting sonar sweep.
* **Directional Aircraft Icons**: Solid semi-transparent **Red** chevrons for planes, **Green** rotors for helicopters, **Amber** highlight for the selected aircraft, and **Magenta** nose heading vectors.
* **Smart Anti-Clutter Tags**: Callsign, altitude (m), and speed (km/h) positioned without overlapping.
* **Interactive Selection**: Tap aircraft directly on the radar or in the scrollable right-hand list to inspect registration, operator/airline, type, squawk, altitude, speed, and heading.
* **Range Toggle**: Switch between `18km`, `46km`, `92km`, and `185km` (`10 / 25 / 50 / 100 nm`).
* **Zero Background Waste**: Only polls `adsb.fi` (1s rate) while the Flights tab is open, and auto-returns to Clock after 10 minutes of inactivity.

<p align="center">
  <img src="images/flight_radar.jpg" alt="flight radar" width="300">
  <img src="images/flight_info.jpg" alt="flight info" width="300">
</p>


### 4. Animated Rain Radar (`RainViewer` + OpenStreetMap)
* **Dark-Mode Map Overlay**: Remaps OpenStreetMap tiles to a sleek dark-navy & slate palette with live RainViewer precipitation frames (`30 mins ago`, `20 mins ago`, `10 mins ago`, `LIVE`) and smooth cross-dissolve transitions.
* **Zoom Toggle**: Instant `280km`, `185km`, and `140km` range zoom with your home location tracked accurately.
* **Weather Summary & Refresh**: Displays current temp, rain chance, last updated timestamp, loading spinner, and manual refresh button.
* **Zero Background Waste**: Only polls when the Rain tab is open and auto-returns to Clock after 10 minutes of inactivity.

---

## Hardware

* **Board**: Guition `JC4827W543C` (ESP32-S3-WROOM-1-N4R8 — 4 MB Flash, 8 MB Octal PSRAM)
* **Display**: 4.3" 480×272 IPS LCD (`NV3041A` QSPI)
* **Touch**: `GT911` Capacitive Touch (I2C)
* **Haptic Feedback *(Optional)***: PWM Vibration Motor Driver Module (`2.5V–5V` mini coin vibrator)
  * `VCC` → `3.3V` (or `5V` depending on module)
  * `GND` → `GND`
  * `IN / PWM` → **`GPIO 17`** *(configurable in `include/pins.h`; the firmware runs identically without it connected)*
* **Case**: 3D-printed case: <https://makerworld.com/en/models/3693577-guition-4-3-inch-esp32-display-case#profileId-4243058>
---

## Architecture

* **Core 1 (`loopTask`)**: LVGL 8.4 rendering, GT911 touch polling, 60fps animations, backlight PWM (`25 kHz`), and non-blocking haptic pulses.
* **Core 0 (`netTask`)**: Wi-Fi, NTP, Web Setup Portal, Spotify Web API, Open-Meteo weather, Yahoo Finance market ticker, `lrclib.net` lyrics, `adsb.fi` radar, and `RainViewer` PNG decoding in PSRAM.

---

## Getting Started

### 1. Case Assembly
1. Apply glue and align the stand to the back of the case
2. Insert board into the front case and align holes.
4. Use four M3 x 15mm bolts or screws to assemble the back

### 2. Build & Flash
1. Open the project in **VS Code** with **PlatformIO**.
2. Build and upload to your `JC4827W543C` (`env:jc4827w543c`, uses `huge_app.csv` partition table).

### 3. First-Time Setup (Web Portal)
1. On first boot (or if Wi-Fi is unreachable for 15s), the device starts a WPA2-protected hotspot:
   * **SSID**: `SpotifyDesk-Setup`
   * **Password**: `spotidesk123`
   * **URL**: `http://192.168.4.1`
2. Enter your **Wi-Fi credentials**, **Latitude / Longitude** (e.g. `-33.8688` and `151.2093` — or a city name but I recommend using lat and long for accuracy), **Timezone** (`AUTO` recommended), and **Night Mode** brightness, then click **Save & Apply**.
3. Once connected to your home Wi-Fi, tap the **top header bar** on the screen to see your device's local IP (`http://192.168.x.x`) and open it in your browser.
4. **Spotify Setup**:
   * Create an app in the [Spotify Developer Dashboard](https://developer.spotify.com/dashboard) and add `http://127.0.0.1:8888/callback` as a Redirect URI.
   * Enter your **Client ID** and **Client Secret** in the setup page, click **1. Authorize with Spotify**, paste the redirected URL into step 2, click **3. Exchange Code for Refresh Token**, and **Save & Apply**.
