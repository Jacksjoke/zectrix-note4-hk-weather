# ZECTRIX NOTE 4 — Hong Kong Weather Dashboard Walkthrough

Complete architecture, UI showcase, HKO warning adaptation, and ESP-IDF v5.4.1 build verification guide for the monochrome **ZECTRIX NOTE 4 Developer Kit (PCB v1.0, ESP32-S3 N16R8, 4.2" 400×300 SSD2683 E-Paper)**.

```mermaid
flowchart LR
    P1["① 本區天氣<br/>Local Weather"] -->|DOWN| P2["② 九天預報<br/>9-Day Forecast"]
    P2 -->|DOWN| P3["③ 十八區溫度<br/>18 Districts Temp"]
    P3 -->|DOWN| P4["④ 大雨及雷暴區域資訊<br/>Heavy Rain & Thunder"]
    P4 -->|DOWN| P5["⑤ 日出日落<br/>Sunrise & Sunset"]
    P5 -->|DOWN| P1
```

> **Hardware Compatibility (per [ZECTRIX NOTE 4 Wiki](https://wiki.zectrix.com/en/software/note4-development-guide)):**
> Targets the **monochrome ZECTRIX NOTE 4 Dev Kit (PCB v1.0, SSD2683)** only. Do **not** flash onto the 4-color **NOTE 4C**. Back up the original 16 MB factory flash before flashing custom firmware.

---

## 1. Visual Previews (Actual 400×300 1bpp E-Paper Framebuffers)

All screenshots below are rendered directly by the firmware's C++17 engine (`components/hk_weather_ui/`) against Hong Kong Observatory Open Data JSON (`lang=tc` and `lang=en`). For interactive bilingual switching in your browser, open [bilingual_demo.html](bilingual_demo.html) (or [demo_viewer.html](demo_viewer.html) & [hko_warnings_demo.html](hko_warnings_demo.html)).

### ① 本區天氣 (Local District Weather)
| Live Weather | Red Rainstorm + Flood + Thunder | Typhoon No. 8 NE + Black Rainstorm |
| :---: | :---: | :---: |
| ![Page 1 Live](previews/page1_local_live.png) | ![Page 1 Storm](previews/page1_local_storm.png) | ![Page 1 Typhoon T8](previews/page1_typhoon_t8.png) |

### ② 九天預報 (9-Day Forecast)
| 3×3 All-Days Grid (Default) | Dual-Line Temperature Trend Chart (`OK` Toggle) |
| :---: | :---: |
| ![Page 2 Grid](previews/page2_9day_grid.png) | ![Page 2 Chart](previews/page2_9day_chart.png) |

### ③ 十八區溫度 (18 Districts Temperature Map)
| 18-District Live Temperature (°C) | 18-District 60-Min Rainfall (`OK` Toggle) |
| :---: | :---: |
| ![Page 3 Temp](previews/page3_map_temp.png) | ![Page 3 Rain](previews/page3_map_rain_storm.png) |

### ④ 大雨及雷暴區域資訊 (Heavy Rain & Thunderstorm Regional Info)
| Active Storm Map & Top-5 Rainfall | Full Warning Bulletins & 18-District Rain (`OK`) | Calm State |
| :---: | :---: | :---: |
| ![Page 4 Storm](previews/page4_storm_active.png) | ![Page 4 Detail](previews/page4_storm_detail.png) | ![Page 4 Calm](previews/page4_storm_calm.png) |

### ⑤ 日出日落 (One-Day Sunrise & Sunset Solar Arc)
| Daytime Solar Progress (14:20) | Nighttime Crescent View (20:05) | Tomorrow Preview (`OK` Toggle) |
| :---: | :---: | :---: |
| ![Page 5 Day](previews/page5_sun_day.png) | ![Page 5 Night](previews/page5_sun_night.png) | ![Page 5 Tomorrow](previews/page5_sun_tomorrow.png) |

### System & Setup Screens
| 21 HKO Warning Signals | Settings Menu (Hold `OK` 1.5s) | 18-District Picker |
| :---: | :---: | :---: |
| ![21 HKO Signals](previews/hko_signals_gallery.png) | ![Settings](previews/settings_menu.png) | ![District Picker](previews/district_picker.png) |

| Boot Splash | Wi-Fi SoftAP Portal | Safe Shutdown (Hold `DOWN` 3s) |
| :---: | :---: | :---: |
| ![Splash](previews/splash.png) | ![Wi-Fi Portal](previews/wifi_portal.png) | ![Shutdown](previews/shutdown.png) |

### English Mode (`English` · Native HKO `lang=en`)
| ① Local Weather (Live) | ① Typhoon T8 NE + Black Rain | ② 9-Day Trend Chart |
| :---: | :---: | :---: |
| ![EN Page 1](previews/en_page1_local_live.png) | ![EN Typhoon T8](previews/en_page1_typhoon_t8.png) | ![EN Page 2 Chart](previews/en_page2_9day_chart.png) |

| ③ 18 Districts Temp Map | ④ Heavy Rain & Storm Map | Settings (`Language / 顯示語言`) |
| :---: | :---: | :---: |
| ![EN Page 3](previews/en_page3_map_temp.png) | ![EN Page 4 Storm](previews/en_page4_storm_active.png) | ![EN Settings](previews/en_settings_menu.png) |

| Interactive District Picker (EN) | 2-QR Wi-Fi Setup (EN) | ⑤ Sunrise & Sunset (EN Daytime) |
| :---: | :---: | :---: |
| ![EN Picker](previews/en_district_picker.png) | ![EN Wi-Fi QR](previews/en_wifi_portal.png) | ![EN Page 5 Day](previews/en_page5_sun_day.png) |

| ⑤ Sunrise & Sunset (EN Night) | ⑤ Tomorrow (`OK` Toggle, EN) | Standby Shutdown (EN) |
| :---: | :---: | :---: |
| ![EN Page 5 Night](previews/en_page5_sun_night.png) | ![EN Page 5 Tomorrow](previews/en_page5_sun_tomorrow.png) | ![EN Shutdown](previews/en_shutdown.png) |

---

## 2. Firmware Architecture & Source Map

| Subsystem | Implementation | Files |
| :--- | :--- | :--- |
| **SSD2683 4.2" EPD** | Official MIT-licensed 400×300 1bpp full/partial refresh driver (`PWR=GPIO6, BUSY=8, RST=9, DC=10, CS=11, SCK=12, MOSI=13`), rail powered off when idle | `components/zectrix_epd/include/zectrix_epd.h`, `components/zectrix_epd/zectrix_epd.cc` |
| **Board & Power Latch** | Immediate `GPIO17` battery latch, ESP32-S3 Light Sleep + 3-button GPIO wakeup (`UP 39` / `DOWN 18` / `OK 0`), unused rail shutdown (`GPIO42/21/46`), Battery ADC (`GPIO4`), Charger (`GPIO1/2`), Green LED (`GPIO3`), PCF8563 RTC (`0x51`) | `components/zectrix_board/zectrix_board.cc`, `components/zectrix_board/include/zectrix_board_config.h` |
| **HKO Open Data Client** | Persistent Keep-Alive HTTPS client (Mozilla Root CA bundle, `24 KB` main stack) fetching `rhrread`, `flw`, `fnd`, `warnsum`, `warningInfo`, `swt` (`lang=tc` / `lang=en`), plus daily `SRS` sunrise/transit/sunset (with offline NOAA HK fallback); Wi-Fi stops immediately after sync | `main/hko_client.cc`, `components/hk_weather_ui/hk_weather_parser.cc` |
| **21 HKO Warning Signals** | Official monochrome emblems (`TC1`–`TC10`, `WRAINA/R/B`, `WTS`, `WMSGNL`, `WFNTSA`, `WL`, `WFIREY/R`, `WHOT`, `WCOLD`, `WFROST`, `WTMW`), priority sorting, 5-min storm-adaptive polling, LED alerts, auto-jump | `components/hk_weather_ui/hk_icons.cc`, `components/hk_weather_ui/hk_dashboard_ui.cc`, `main/app_main.cc` |
| **Hong Kong Vector Map** | Simplified WGS84 HK coastline & islands + 27 HKO temperature stations mapped to 18 districts | `components/hk_weather_ui/hk_map_data.cc` |
| **Traditional Chinese Fonts** | 5,568 `PingFangHK` glyphs (`12/14/16 px` + `42 px` numerals, ~670 KB in flash via `EMBED_FILES`), including HK place chars (`鱲`, `滘`, `鰂`, `筲`) | `tools/generate_hk_fonts.py`, `main/assets/*.zfont`, `components/hk_weather_ui/hk_canvas.cc` |
| **Wi-Fi Portal & RTC** | NVS + Kconfig config, on-device 2-QR setup screen (`hk_qrcode.cc`), Captive Portal DNS (`UDP 53`), bilingual mobile web portal (`ZECTRIX-HK-WX` / `http://192.168.4.1`, `/scan`), SNTP (`stdtime.gov.hk`, `HKT-8`) synced to PCF8563 RTC | `main/wifi_portal.cc`, `components/hk_weather_ui/hk_qrcode.cc`, `main/Kconfig.projbuild` |

---

## 3. Verified ESP-IDF v5.4.1 Build Results

- **Toolchain:** ESP-IDF `v5.4.1`, `xtensa-esp32s3-elf-g++` (`GCC 14.2.0`), C++17 (`-fno-exceptions`), zero warnings across all project sources.
- **Host Unit Tests:** `clang++ -O2 -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror` passed live HKO (`lang=tc` & `lang=en`), Red Rainstorm, and Typhoon No. 8 NE + Black Rainstorm test scenarios (`tools/host_preview.cc`).
- **Compiled Binaries (`v2.0.0`):**
  - `release/zectrix-note4-hk-weather-merged.bin` — **`1,995,488` bytes (`0x1e72e0`)**, flashable directly at `0x0` (tracked in Git & published in Release `v2.0.0`)
  - Local `idf.py build` outputs (`build/` is gitignored): `zectrix_hk_weather.bin` (`1,929,952` B, `63%` free in 5 MB `factory` partition), `bootloader.bin` (`21,088` B, `36%` free), `partition-table.bin` (`3,072` B)
- **Memory Footprint (`idf.py size`):**
  - Flash Code (`.text`): `857,834` B
  - Flash Data (`.rodata` including `.zfont` assets & Mozilla CRT bundle): `939,560` B
  - Internal DIRAM: `152,707` B used (`44.68%`), **`189,053` B free** + **8 MB Octal PSRAM**
  - Active CPU: **`80 MHz`** · Main stack: **`24 KB`** · System event stack: **`4 KB`**

See [FLASHING_GUIDE.md](FLASHING_GUIDE.md) for flashing commands and checksums, and [HKO_WARNING_SIGNALS.md](HKO_WARNING_SIGNALS.md) for the complete warning signal specification.
