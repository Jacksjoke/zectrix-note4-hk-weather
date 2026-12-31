# ZECTRIX NOTE 4 — Hong Kong Weather Dashboard Walkthrough

Complete architecture, UI showcase, HKO warning adaptation, and ESP-IDF v5.4.1 build verification guide for the monochrome **ZECTRIX NOTE 4 Developer Kit (PCB v1.0, ESP32-S3 N16R8, 4.2" 400×300 SSD2683 E-Paper)**.

```mermaid
flowchart LR
    P1["① 本區天氣<br/>Local Weather"] -->|DOWN| P2["② 九天預報<br/>9-Day Forecast"]
    P2 -->|DOWN| P3["③ 十八區實時地圖<br/>18 Districts Live Map"]
    P3 -->|DOWN| P4["④ 大雨及雷暴區域資訊<br/>Heavy Rain & Thunder"]
    P4 -->|DOWN| P5["⑤ 風暴路徑圖<br/>Storm Track Map"]
    P5 -->|DOWN| P6["⑥ 天文及潮位<br/>Astronomy & Tides"]
    P6 -->|DOWN| P1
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

### ③ 十八區實時地圖 (18 Districts Live Map)
| 18-District Live Temperature (°C) | 18-District 60-Min Rainfall (`OK` Toggle) |
| :---: | :---: |
| ![Page 3 Temp](previews/page3_map_temp.png) | ![Page 3 Rain](previews/page3_map_rain_storm.png) |

### ④ 大雨及雷暴區域資訊 (Heavy Rain & Thunderstorm Regional Info)
| Active Storm Map & Top-5 Rainfall | Full Warning Bulletins & 18-District Rain (`OK`) | Calm State |
| :---: | :---: | :---: |
| ![Page 4 Storm](previews/page4_storm_active.png) | ![Page 4 Detail](previews/page4_storm_detail.png) | ![Page 4 Calm](previews/page4_storm_calm.png) |

### ⑤ 風暴路徑圖 (Tropical Cyclone Track Map)
| Active Super Typhoon Track Map | TC Bulletin & HKT Forecast Table (`OK`) | Calm Season Basin Monitor |
| :---: | :---: | :---: |
| ![Page 5 Active Track](previews/page5_storm_track_active.png) | ![Page 5 TC Detail](previews/page5_storm_track_detail.png) | ![Page 5 Calm](previews/page5_storm_track_calm.png) |

| Official 5-Tier HKO TC Signal Reference (Calm `OK` Toggle) |
| :---: |
| ![Page 5 Signal Scale](previews/page5_storm_track_scale.png) |

### ⑥ 天文及潮位 (Hong Kong Astronomy & Tides)
| Unified 24h Sky-Meets-Sea Horizon (Default) | Hong Kong 7-Station Live Tide Map (`OK` Toggle) |
| :---: | :---: |
| ![Page 6 Sky-Sea Horizon](previews/page6_astro_tide_wave.png) | ![Page 6 7-Station Map](previews/page6_astro_tide_stations.png) |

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

| Interactive District Picker (EN) | 2-QR Wi-Fi Setup (EN) | ⑤ Active Typhoon Track (EN) |
| :---: | :---: | :---: |
| ![EN Picker](previews/en_district_picker.png) | ![EN Wi-Fi QR](previews/en_wifi_portal.png) | ![EN Page 5 Active](previews/en_page5_storm_track_active.png) |

| ⑤ TC Bulletin & Table (EN `OK`) | ⑤ Calm Basin & Rings (EN) | ⑤ TC Signal Scale (EN Calm `OK`) |
| :---: | :---: | :---: |
| ![EN Page 5 Detail](previews/en_page5_storm_track_detail.png) | ![EN Page 5 Calm](previews/en_page5_storm_track_calm.png) | ![EN Page 5 Scale](previews/en_page5_storm_track_scale.png) |

| ⑥ Sky-Meets-Sea Horizon (EN) | ⑥ HK 7-Station Live Tide Map (EN `OK`) | Standby Shutdown (EN) |
| :---: | :---: | :---: |
| ![EN Page 6 Horizon](previews/en_page6_astro_tide_wave.png) | ![EN Page 6 7-Station Map](previews/en_page6_astro_tide_stations.png) | ![EN Shutdown](previews/en_shutdown.png) |

---

## 2. Firmware Architecture & Source Map

| Subsystem | Implementation | Files |
| :--- | :--- | :--- |
| **SSD2683 4.2" EPD** | Official MIT-licensed 400×300 1bpp full/partial refresh driver (`PWR=GPIO6, BUSY=8, RST=9, DC=10, CS=11, SCK=12, MOSI=13`), rail powered off when idle | `components/zectrix_epd/include/zectrix_epd.h`, `components/zectrix_epd/zectrix_epd.cc` |
| **Board & Power Latch** | Immediate `GPIO17` battery latch, ESP32-S3 Light Sleep + 3-button GPIO wakeup (`UP 39` / `DOWN 18` / `OK 0`), unused rail shutdown (`GPIO42/21/46`), Battery ADC (`GPIO4`), Charger (`GPIO1/2`), Green LED (`GPIO3`), PCF8563 RTC (`0x51`) | `components/zectrix_board/zectrix_board.cc`, `components/zectrix_board/include/zectrix_board_config.h` |
| **HKO Open Data Client** | Persistent Keep-Alive HTTPS client (Mozilla Root CA bundle, `24 KB` main stack) fetching `rhrread`, `flw`, `fnd`, `warnsum`, `warningInfo`, `swt` (`lang=tc` / `lang=en`), daily `SRS`/`MRS`/`HLT`/`HHOT` (with offline NOAA HK & Meeus lunar fallback), 5-min real-time `ALL_en.csv` tides, and official `tc_list.xml` / `hko_tctrack_{id}.xml` tropical cyclone tracks while capturing HKO's live HTTPS `Date:` header (±1 s) on every sync; Wi-Fi stops immediately after sync | `main/hko_client.cc`, `components/hk_weather_ui/hk_weather_parser.cc` |
| **21 HKO Warning Signals** | Official monochrome emblems (`TC1`–`TC10`, `WRAINA/R/B`, `WTS`, `WMSGNL`, `WFNTSA`, `WL`, `WFIREY/R`, `WHOT`, `WCOLD`, `WFROST`, `WTMW`), priority sorting, 5-min storm-adaptive polling, LED alerts, auto-jump | `components/hk_weather_ui/hk_icons.cc`, `components/hk_weather_ui/hk_dashboard_ui.cc`, `main/app_main.cc` |
| **HK & Regional Vector Maps** | Simplified WGS84 HK coastline & islands + 27 HKO stations mapped to 18 districts (Pages ③–④), plus South China Sea / Western North Pacific coastlines & 400/800 km HK alert rings (Page ⑤) | `components/hk_weather_ui/hk_map_data.cc` |
| **Traditional Chinese Fonts** | 5,568 `PingFangHK` glyphs (`12/14/16 px` + `42 px` numerals, ~670 KB in flash via `EMBED_FILES`), including HK place chars (`鱲`, `滘`, `鰂`, `筲`) | `tools/generate_hk_fonts.py`, `main/assets/*.zfont`, `components/hk_weather_ui/hk_canvas.cc` |
| **Wi-Fi Portal & RTC** | NVS + Kconfig config, on-device 2-QR setup screen (`hk_qrcode.cc`), Captive Portal DNS (`UDP 53`), bilingual mobile web portal (`ZECTRIX-HK-WX` / `http://192.168.4.1`, `/scan`), HKO official SNTP (`stdtime.gov.hk`, `HKT-8`) + HKO HTTPS `Date:` clock lock written to quartz PCF8563 RTC and reloaded on every Light Sleep wakeup | `main/wifi_portal.cc`, `components/hk_weather_ui/hk_qrcode.cc`, `main/Kconfig.projbuild` |

---

## 3. Verified ESP-IDF v5.4.1 Build Results

- **Toolchain:** ESP-IDF `v5.4.1`, `xtensa-esp32s3-elf-g++` (`GCC 14.2.0`), C++17 (`-fno-exceptions`), zero warnings across all project sources.
- **Host Unit Tests:** `clang++ -O2 -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror` passed live HKO (`lang=tc` & `lang=en`), Red Rainstorm, Typhoon No. 8 NE + Black Rainstorm, HKO Tropical Cyclone Track XML (`tc_list.xml` / `hko_tctrack_*.xml` + CPA interpolation), HKO `HLT`/`HHOT`/`MRS`/`SRS` + live 7-station CSV, and HTTP `Date:` / ISO-8601 epoch parser test suites (`tools/host_preview.cc`).
- **Compiled Binaries (`v2.0.0`):**
  - `release/zectrix-note4-hk-weather-merged.bin` — **`2,044,288` bytes (`0x1f3180`)**, flashable directly at `0x0`
  - Local `idf.py build` outputs (`build/` is gitignored): `zectrix_hk_weather.bin` (`1,978,752` B, `62%` free in 5 MB `factory` partition), `bootloader.bin` (`21,088` B, `36%` free), `partition-table.bin` (`3,072` B)
- **Memory Footprint (`idf.py size`):**
  - Flash Code (`.text`): `899,958` B
  - Flash Data (`.rodata` including `.zfont` assets & Mozilla CRT bundle): `946,248` B
  - Internal DIRAM: `153,595` B used (`44.94%`), **`188,165` B free** + **8 MB Octal PSRAM**
  - Active CPU: **`80 MHz`** · Main stack: **`24 KB`** · System event stack: **`4 KB`**

See [FLASHING_GUIDE.md](FLASHING_GUIDE.md) for flashing commands and checksums, and [HKO_WARNING_SIGNALS.md](HKO_WARNING_SIGNALS.md) for the complete warning signal specification.
