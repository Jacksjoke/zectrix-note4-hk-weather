# ZECTRIX NOTE 4 — Hong Kong Weather Dashboard (香港天氣儀表板)

ESP-IDF 5.4+ firmware for the monochrome **ZECTRIX NOTE 4 Developer Kit (PCB v1.0, ESP32-S3 N16R8, 4.2" 400×300 SSD2683 E-Paper)** displaying live **Hong Kong Observatory (HKO)** weather, tropical cyclone tracks, astronomy, and tide data across six circularly-linked **bilingual (Traditional Chinese & English)** pages:

> **① 本區天氣 → ② 九天預報 → ③ 十八區實時地圖 → ④ 大雨及雷暴區域資訊 → ⑤ 風暴路徑圖 → ⑥ 天文及潮位 → ① 本區天氣**
> *(English: **① Local → ② 9-Day → ③ 18 Districts Live Map → ④ Heavy Rain & Storm → ⑤ Storm Track → ⑥ Astronomy & Tides → ① Local**)*

> **Hardware Scope Warning (per [ZECTRIX NOTE 4 Wiki](https://wiki.zectrix.com/en/software/note4-development-guide)):**
> This firmware targets the **monochrome NOTE 4 Developer Kit (PCB v1.0, SSD2683)** only. Do **not** flash it onto the 4-color **NOTE 4C**. Back up your 16 MB factory flash before flashing custom firmware.

---

## Pre-Built Firmware & Local Documentation

- **Latest GitHub Release:** [`v2.0.0`](https://github.com/Jacksjoke/zectrix-note4-hk-weather/releases/tag/v2.0.0) (pre-built `.bin`, `SHA256SUMS.txt` & Full-HD Demo Video)
- **Full-HD Hardware Feature Demo Video (`1080p`, 68 s):** [`docs/zectrix-note4-hk-weather-demo.mp4`](docs/zectrix-note4-hk-weather-demo.mp4) · [Direct Download (`v2.0.0` Release)](https://github.com/Jacksjoke/zectrix-note4-hk-weather/releases/download/v2.0.0/zectrix-note4-hk-weather-demo.mp4)
- **Ready-to-Flash Merged Firmware (`0x0`, `v2.0.0`):** [`release/zectrix-note4-hk-weather-merged.bin`](release/zectrix-note4-hk-weather-merged.bin) (`2,044,288` bytes, verified via [`release/SHA256SUMS.txt`](release/SHA256SUMS.txt))
- **Architecture & Visual Walkthrough:** [`docs/WALKTHROUGH.md`](docs/WALKTHROUGH.md)
- **HKO 21 Warning Signals Guide:** [`docs/HKO_WARNING_SIGNALS.md`](docs/HKO_WARNING_SIGNALS.md)
- **Flashing & First-Boot Setup Guide:** [`docs/FLASHING_GUIDE.md`](docs/FLASHING_GUIDE.md)
- **Interactive Browser Previews (Standalone HTML):** [`docs/bilingual_demo.html`](docs/bilingual_demo.html) · [`docs/demo_viewer.html`](docs/demo_viewer.html) · [`docs/hko_warnings_demo.html`](docs/hko_warnings_demo.html) · [`docs/setup_page_demo.html`](docs/setup_page_demo.html) · [`docs/full_polish_showcase.html`](docs/full_polish_showcase.html)
- **400×300 E-Paper Screenshots (41 TC + EN PNGs):** [`docs/previews/`](docs/previews/)

---

## Features

### 6 Circular Weather, Storm Track & Astronomy Pages
1. **① 本區天氣 (Local District Weather)**
   - Live temperature from the official HKO automatic weather station mapped to your chosen district (all 18 Hong Kong districts supported and persisted in NVS).
   - Crisp monochrome HKO weather icon (`50–93`), relative humidity, past-60-minute district rainfall, UV index, Local Weather Forecast (`flw`) with outlook, and **official monochrome HKO warning signal emblems** (`TC1`, `TC3`, `TC8NE/SE/NW/SW`, `TC9`, `TC10`, Amber/Red/Black Rainstorm, Thunderstorm, Monsoon ball, Flooding, Landslip, Fire, Hot/Cold/Frost, Tsunami) prioritized by severity—automatically elevating tropical cyclone bulletins (`flw.tcInfo` / `tcmessage`) when a typhoon signal is in force.
2. **② 九天預報 (9-Day Weather Forecast)**
   - **Grid View (default):** All 9 forecast days visible simultaneously in a 3×3 layout with date, weekday, HKO icon, min/max temperature, humidity range, Probability of Significant Rain (`PSR`), and short weather summary.
   - **Trend Chart View (press `OK`):** Dual-line 9-day max/min temperature chart plus full HKO 9-day general situation (`fnd`).
3. **③ 十八區實時地圖 (18 Districts Live Map)**
   - Accurate simplified Hong Kong coastline and islands map with relief shading, North compass rose, accurate `10 km` scale bar, haloed non-overlapping callouts, and highlighted home district.
   - Complete 18-district live readout panel with inline relative temperature slider bars on the right; press `OK` to toggle **60分鐘雨量 (mm)** with 3-tier severity badges (`10+` / `30+` / `70+ mm`) and inline rain bars.
4. **④ 大雨及雷暴區域資訊 (Heavy Rain & Thunderstorm Regional Info)**
   - Status banner chips for **暴雨警告** (黃/紅/黑雨), **雷暴警告**, **新界北部水浸特別報告**, and **局部地區大雨提示**.
   - Regional rainfall intensity (`1–9`, `10–29`, `≥30`, `≥70 mm`) and regional lightning (`⚡`) map across Hong Kong, top-5 affected districts rainfall bar chart, and active `warningInfo` / `swt` advisories.
   - Press `OK` to toggle **警告詳情全文及十八區雨量表**.
5. **⑤ 風暴路徑圖 (Tropical Cyclone Track Map)**
   - Automatically monitors official HKO Tropical Cyclone XML (`tc_list.xml` + `hko_tctrack_{id}.xml`; battery-smart 3-hour check when calm, live on every sync whenever a storm or typhoon signal is active).
   - **Track Map View (Default):** Auto-framed Western North Pacific & South China Sea vector coastline map (South China/Vietnam, Hainan, Taiwan, Luzon, Okinawa) with Hong Kong's official **`400 km` & `800 km`** dashed alert range rings, past solid track, current spiral typhoon eye, 5-day dashed forecast track with unique HKT day markers, plus right telemetry sidebar (intensity category, max sustained wind `km/h`, distance & compass bearing from HK, Closest Point of Approach `CPA` with interpolated HKT time, and upcoming forecast fixes). During calm season, displays regional basin status and local wind forecast.
   - **Details / Signal Scale View (press `OK`):** When a storm is active, displays the full HKO tropical cyclone bulletin (`flw.tcInfo` / `tcmessage`) and HKT coordinate/wind/distance-to-HK table; when calm, displays the official 5-tier HKO Tropical Cyclone Warning Signal Reference (`TC1`, `TC3`, `TC8`, `TC9`, `TC10`) with monochrome emblems.
6. **⑥ 天文及潮位 (Hong Kong Astronomy & Tides)**
   - **Unified 24-Hour Sky-Meets-Sea Horizon (Default):** A single continuous `00:00–24:00` horizon axis divides the Sky (graceful HKO **`SRS`** / NOAA Hong Kong solar elevation arc with live sunburst, peak altitude, pure geometric Meeus **Moon Phase** disc + HKO **`MRS`** moonrise/moonset, Spring/Neap tide regime `大潮/中潮/小潮`, and giant `42 px` live measured tide readout & storm-surge residual) from the Sea directly aligned below (silky double-contour topographic 24-hour astronomical tide wave from official HKO **`HHOT`** auto-mapped to your nearest tide station, unbroken vertical `NOW` sky-to-sea beam, and editorial **`HLT`** High/Low callout flags with inverted next-tide highlight).
   - **Hong Kong 7-Station Live Tide Map (press `OK`):** Full Hong Kong coastline & islands vector map plotting all 7 real-time 5-minute HKO tide gauges (`QUB 鰂魚涌`, `TPK 大埔滘`, `TMW 大廟灣`, `TBT 尖鼻咀`, `SPW 石壁`, `TAO 大澳`, `WAG 橫瀾島` from `ALL_en.csv`) with haloed non-overlapping callouts, nearest home station highlighted, and a clean full-height 7-station gauge slider sidebar & full-HK tide range footer.

### Hardware & Platform Support
- **Display:** Official MIT-licensed `components/zectrix_epd` SSD2683 driver (`400×300` 1bpp, full & partial refresh, external panel power rail `GPIO6` powered down whenever idle).
- **Power & Battery (`v2.0.0` Ultra-Low-Power Engine):**
  - Asserts `GPIO17` battery power latch immediately at boot; reads real battery voltage/percentage (`GPIO4 / ADC1_CH3`) and charger state (`GPIO1 / GPIO2`); safe 3-second `DOWN` long-press shutdown releases `GPIO17` (with deep-sleep fallback on USB).
  - **ESP32-S3 Light Sleep + Instant 3-Button GPIO Wakeup:** Enters `esp_light_sleep_start()` between auto-switches and syncs (~1 mA), waking immediately via hardware GPIO on `UP (39)`, `DOWN (18)`, and `OK (0)`.
  - **Wi-Fi On-Demand + Keep-Alive TLS:** Connects Wi-Fi only during scheduled syncs, reuses 1 persistent HTTPS connection across all HKO endpoints, and immediately calls `esp_wifi_stop()` afterward.
  - **Rail & Clock Optimization:** Runs active CPU at `80 MHz`, powers off unused rails (`GPIO42` audio/peripheral rail during sleep, `GPIO21` NFC, `GPIO46` speaker PA), syncs SNTP every 12 h (PCF8563 RTC keeps time), and automatically enters an **Overnight Quiet Window (`00:00–06:30` HKT)** (pausing page rotation & stretching polling to 60 min — bypassed automatically if any severe HKO warning is active).
- **Time & RTC:** Locks directly to **Hong Kong Observatory actual time (`HKT-8`)** via HKO's official NTP server (`stdtime.gov.hk`) and HKO's live HTTPS `Date:` header (`data.weather.gov.hk`, ±1 s on every weather sync), persisted to the onboard 32.768 kHz quartz **PCF8563 RTC** (`I2C 0x51`, `SDA=GPIO47`, `SCL=GPIO48`) and reloaded on every wakeup to eliminate ESP32-S3 Light Sleep RC drift.
- **Fonts:** Embedded `PingFangHK` Traditional Chinese `.zfont` bitmaps (`12px`, `14px`, `16px`, 5,568 glyphs including Big5 Level 1 + Hong Kong place names like `鱲/滘/鰂/筲` + `42px` hero numerals) stored in flash rodata.
- **Bilingual Traditional Chinese & English (`繁體中文` / `English`):**
  - Switch language anytime from **Settings Menu → `顯示語言 / Language`** (hold `OK` 1.5s), inside the **Mobile Setup Web Portal** (`繁體中文 | EN` header switch + form selector), or at compile time (`CONFIG_HKWX_DEFAULT_LANG_EN`).
  - Persisted in NVS (`"lang"` key) and automatically switches all 6 live HKO Open Data feeds (`rhrread`, `flw`, `fnd`, `warnsum`, `warningInfo`, `swt`) between `lang=tc` and `lang=en`, updating all 6 weather, storm track & astronomy pages, 18 district names, 27 HKO station names, 7 tide station names, tropical cyclone names/intensities, warning emblems/bulletins, Settings, Interactive Map Picker, 2-QR Setup screen, Splash, and Shutdown poster.
- **Idle Auto-Switch (All 6 Pages):** Automatically rotates `① → ② → ③ → ④ → ⑤ → ⑥ → ①` every **60 seconds** when there is no manual button control (configurable to `30s`, `60s`, `2 min`, `5 min`, or `Off` in the Settings Menu or Web Setup Portal). Any manual `UP`/`DOWN`/`OK` press immediately resets the timer with a ≥60-second reading grace pause.
- **QR-Code + Captive Portal Wi-Fi Setup:** On-device 2-step QR screen (Step ① `WIFI:T:nopass;S:ZECTRIX-HK-WX;;` for 1-tap phone hotspot join, Step ② `http://192.168.4.1` fallback QR), built-in Captive Portal DNS (`UDP 53`) so iOS/Android auto-popup the bilingual setup page, live nearby 2.4 GHz Wi-Fi scanner (`/scan`), password show/hide toggle, and grouped 18-district picker.
- **HKO Severe Warning Adaptation:**
  - Persistent `⚠` header badge (`⚠T8`, `⚠黑雨`, `⚠紅雨`, `⚠雷暴`, etc.) visible across **all 6 pages**.
  - **Storm-adaptive fast polling:** automatically shortens HKO refresh interval from 15 min down to **5 min** (`CONFIG_HKWX_STORM_REFRESH_MIN`) whenever any Tropical Cyclone, Rainstorm, Thunderstorm, Flooding, Landslip, or Localized Heavy Rain warning is active.
  - **New/upgraded alert response:** pulses the onboard green LED (`GPIO3`) 3 times and (when `alert_auto_jump` is enabled in Settings / Kconfig) automatically jumps to **Page ①** for Typhoon signals or **Page ④** for Rainstorm / Thunderstorm / Flooding / Localized Heavy Rain warnings.

---

## Hardware Pin Map (ZECTRIX NOTE 4 PCB v1.0)

| Subsystem | Function | ESP32-S3 GPIO / Address |
| :--- | :--- | :--- |
| **E-Paper (SSD2683)** | Power / BUSY / RST / DC / CS / SCK / MOSI | `6 / 8 / 9 / 10 / 11 / 12 / 13` |
| **Buttons (Active Low)** | `UP` / `DOWN (Power)` / `OK (BOOT)` | `39 / 18 / 0` |
| **Power & Battery** | Battery Latch / Green LED / Battery ADC | `17 / 3 / 4 (ADC1_CH3)` |
| **Charger Status** | `STDBY_H` (Full) / `CHRG_L` (Charging) | `1 / 2` |
| **I2C & RTC** | `SDA` / `SCL` / `PCF8563` / `RTC INT` | `47 / 48 / 0x51 / 5` |
| **USB Type-C** | Native USB D- / D+ | `19 / 20` |

---

## Physical Button Controls

| Button | Action | Behavior |
| :--- | :--- | :--- |
| **DOWN (`GPIO18`)** | Short click | Next page: `① 本區天氣 → ② 九天預報 → ③ 十八區實時地圖 → ④ 大雨及雷暴區域資訊 → ⑤ 風暴路徑圖 → ⑥ 天文及潮位 → ①` |
| **UP (`GPIO39`)** | Short click | Previous page: `① → ⑥ → ⑤ → ④ → ③ → ② → ①` |
| **OK (`GPIO0`)** | Short click | Page ①: Refresh HKO · Page ②: Grid ↔ Chart · Page ③: Temp ↔ Rain · Page ④: Map ↔ Details · Page ⑤: Track Map ↔ TC Bulletin / Signal Scale · Page ⑥: Sky-Sea Horizon ↔ 7-Station Tide Map |
| **OK (`GPIO0`)** | Hold 1.5 s | Open **Settings Menu** (Home District, **Language TC/EN**, Refresh Interval, Auto-Cycle, Alert Auto-Jump, Sync Now, Wi-Fi QR Portal) |
| **DOWN (`GPIO18`)** | Hold 3.0 s | Safe shutdown (renders standby screen, powers off EPD rail, cuts `GPIO17` battery latch) |

---

## Build & Flash (ESP-IDF 5.4+)

Zero external ESP Component Registry downloads are required.

```bash
# 1. Load your ESP-IDF 5.4+ environment
# . $HOME/esp/esp-idf/export.sh

# 2. Select ESP32-S3 target
idf.py set-target esp32s3

# 3. (Optional) Pre-configure Wi-Fi SSID, password, and default district
#    Navigate to: "Hong Kong Weather Dashboard (ZECTRIX NOTE 4)"
idf.py menuconfig

# 4. Build firmware
idf.py build

# 5. Flash and monitor (replace port with your macOS /dev/cu.usbmodem*, Linux /dev/ttyACM0, or Windows COMx)
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

> **Manual Download Mode:** If the serial port does not appear, keep USB-C connected, hold the front circular **OK / BOOT (`GPIO0`)** button, press the recessed **RESET** pinhole on the left side once, then release **BOOT**.

---

## Hong Kong Observatory Open Data Endpoints Used

All endpoints use `https://data.weather.gov.hk/weatherAPI/opendata/weather.php` with `lang=tc` or `lang=en` (matching the selected language) over HTTPS (verified via ESP-IDF's Mozilla Root CA bundle):
- `dataType=rhrread` — Current Weather Report (27 temperature stations mapped to 18 districts, 18-district 60-min rainfall, humidity, UV index, regional lightning, weather icons)
- `dataType=flw` — Local Weather Forecast & Outlook
- `dataType=fnd` — 9-Day Weather Forecast (`ForecastIcon`, min/max temp, RH, `PSR`, wind, summary)
- `dataType=warnsum` — Weather Warning Summary (`WRAIN`, `WTS`, `WFNTSA`, `WL`, `WTCSGNL`, etc.)
- `dataType=warningInfo` — Detailed Weather Warning Bulletins & Affected Regions
- `dataType=swt` — Special Weather Tips (including **局部地區大雨提示** Localized Heavy Rain Advisory)
- `opendata.php?dataType=SRS&rformat=json&year=YYYY&month=M&day=D` — Official Daily Sunrise, Sun Transit & Sunset times (cached once per HKT day, with offline NOAA Hong Kong fallback)
- `opendata.php?dataType=MRS&rformat=json&year=YYYY&month=M&day=D` — Official Daily Moonrise, Moon Transit & Moonset times (cached once per HKT day, paired with Meeus lunar phase & illumination)
- `opendata.php?dataType=HLT&station=CODE&rformat=json&year=YYYY&month=M&day=D` — Official Daily Astronomical High & Low Tide times & heights (cached once per HKT day for nearest HK tide station)
- `opendata.php?dataType=HHOT&station=CODE&rformat=json&year=YYYY&month=M&day=D` — Official 24-Hour Astronomical Tide Heights (cached once per HKT day)
- `hko_data/tide/ALL_en.csv` — Real-time 5-minute provisional tide heights across all 7 Hong Kong Observatory tide stations (`QUB`, `TPK`, `TMW`, `TBT`, `SPW`, `TAO`, `WAG`)
- `https://www.weather.gov.hk/wxinfo/currwx/tc_list.xml` & `hko_tctrack_{id}.xml` — Official HKO Tropical Cyclone list and past/analysis/5-day forecast track XML (UTC timestamps converted to HKT, with Haversine distance, bearing, and Closest Point of Approach to Hong Kong)

---

## Host Visual Simulator & Font Regeneration (macOS)

You can compile and test the exact `hk_weather_ui` C++17 rendering & JSON parsing engine on macOS without hardware:

```bash
# Regenerate embedded .zfont assets (optional)
python3 tools/generate_hk_fonts.py

# Build and run the 400x300 host simulator + JSON unit tests
clang++ -O2 -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror \
  -Icomponents/hk_weather_ui/include \
  components/hk_weather_ui/*.cc tools/host_preview.cc \
  -lz -o /tmp/host_preview
```

## License

MIT License (incorporating the MIT-licensed `components/zectrix_epd` and board adapters from the official `itopinion/zectrix-note4-epd-demo` reference project).
