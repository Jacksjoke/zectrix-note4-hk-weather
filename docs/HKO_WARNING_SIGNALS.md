# Hong Kong Observatory (HKO) Warning Signal Adaptation Guide

This firmware implements full adaptation for all **21 official Hong Kong Observatory warning signals** plus **Special Weather Tips (`swt`)** including **局部地區大雨提示 (Localized Heavy Rain Advisory)**.

For an interactive browser preview, open [hko_warnings_demo.html](hko_warnings_demo.html).

![All 21 Official Monochrome HKO Warning Emblems](previews/hko_signals_gallery.png)

---

## 1. All 21 Supported HKO Warning Emblems

Emblems are custom vector-rendered in pure 1bpp monochrome (`components/hk_weather_ui/hk_icons.cc`) for sharp legibility on the 4.2" 400×300 SSD2683 E-Paper display.

| Priority | Category | HKO `warnsum` Key | HKO Signal `code` | Traditional Chinese Name | Header Chip |
| :---: | :--- | :--- | :--- | :--- | :--- |
| 1 | Tropical Cyclone | `WTCSGNL` | `TC10` | 十號颶風信號 | `⚠T10` |
| 2 | Tropical Cyclone | `WTCSGNL` | `TC9` | 九號烈風或暴風風力增強信號 | `⚠T9` |
| 3 | Tropical Cyclone | `WTCSGNL` | `TC8NE` / `TC8SE` / `TC8NW` / `TC8SW` | 八號東北/東南/西北/西南烈風或暴風信號 | `⚠T8NE` … |
| 4 | Rainstorm | `WRAIN` | `WRAINB` | 黑色暴雨警告信號 | `⚠黑雨` |
| 5 | Rainstorm | `WRAIN` | `WRAINR` | 紅色暴雨警告信號 | `⚠紅雨` |
| 6 | Tsunami | `WTMW` | `WTMW` | 海嘯警告 | `⚠海嘯` |
| 7 | Tropical Cyclone | `WTCSGNL` | `TC3` | 三號強風信號 | `⚠T3` |
| 8 | Rainstorm | `WRAIN` | `WRAINA` | 黃色暴雨警告信號 | `⚠黃雨` |
| 9 | Flooding | `WFNTSA` | `WFNTSA` | 新界北部水浸特別報告 | `⚠水浸` |
| 10 | Landslip | `WL` | `WL` | 山泥傾瀉警告 | `⚠山泥` |
| 11 | Thunderstorm | `WTS` | `WTS` | 雷暴警告 | `⚠雷暴` |
| 12 | Tropical Cyclone | `WTCSGNL` | `TC1` | 一號戒備信號 | `⚠T1` |
| 13 | Monsoon | `WMSGNL` | `WMSGNL` | 強烈季候風信號 | `⚠季候風` |
| 14 | Fire Danger | `WFIRE` | `WFIRER` / `WFIREY` | 紅色 / 黃色火災危險警告 | `⚠紅火` / `⚠黃火` |
| 15 | Temperature | `WHOT` / `WCOLD` / `WFROST` | `WHOT` / `WCOLD` / `WFROST` | 酷熱 / 寒冷 / 霜凍警告 | `⚠酷熱` / `⚠寒冷` / `⚠霜凍` |

Cancelled warnings (`actionCode == "CANCEL"`) are automatically excluded, and active warnings are sorted by severity priority so the highest-impact signals always appear first.

---

## 2. Visual Adaptation Across All 6 Pages

| Screen | Behavior When Warnings Are Active |
| :--- | :--- |
| **Top Header (All 6 Pages)** | Displays an inverted high-contrast warning badge (TC/EN localized, e.g. `⚠T8NE`, `⚠黑雨` / `⚠BLK`, `⚠紅雨` / `⚠RED`, `⚠雷暴` / `⚠TS`, `⚠大雨` / `⚠HVY`) beside the page title so alerts remain visible regardless of which page is open. |
| **① 本區天氣 (Local Weather)** | Renders a high-contrast framed warning bar with up to **4** official monochrome emblems (`24×24 px`) and localized TC/EN short labels (plus active timestamp when 1–2 signals are active). When a Typhoon signal is active (`TC1`–`TC10`), automatically elevates live Tropical Cyclone bulletins (`flw.tcInfo` / `rhrread.tcmessage`) into the main forecast box. |
| **② 九天預報 (9-Day Forecast)** | Retains the global `⚠` header chip while keeping all 9 days readable. |
| **③ 十八區實時地圖 (18 Districts Live Map)** | Shows `⚠` header chip; press `OK` to switch from temperature to live 60-minute district rainfall (`mm`) with 3-tier severity badges (`10+` / `30+` / `70+ mm`). |
| **④ 大雨及雷暴區域資訊** | Highlights 4 dedicated status chips (**暴雨警告**, **雷暴警告**, **北區水浸**, **局部大雨**), renders the HK regional rainfall & lightning (`⚡`) map, top-5 rainfall districts bar chart, and full `warningInfo` + `swt` bulletins (`OK` toggle). |
| **⑤ 風暴路徑圖 (Storm Track Map)** | Plots the official HKO tropical cyclone past, current, and 5-day forecast track on the Western Pacific & South China Sea map with Hong Kong `400 km` & `800 km` alert rings, center wind speed, distance/bearing, and Closest Point of Approach (`CPA`); press `OK` for the full TC bulletin and HKT forecast coordinate table (or the 5-tier HKO TC Signal Reference during calm season). |
| **⑥ 天文及潮位 (Astronomy & Tides)** | Retains the global `⚠` header chip above the 24-hour tide curve, Sun/Moon rise & set times, and 7-station real-time gauges, displaying live storm-surge delta (`實測 − 天文預測`) during typhoons or monsoons. |

| Typhoon No. 8 NE + Black Rainstorm (Page ①) | Red Rainstorm + Flood + Thunder (Page ①) | Heavy Rain & Thunder Map (Page ④) |
| :---: | :---: | :---: |
| ![T8 + Black Rain](previews/page1_typhoon_t8.png) | ![Red Rain + Flood](previews/page1_local_storm.png) | ![Page 4 Storm](previews/page4_storm_active.png) |

---

## 3. Storm-Adaptive Polling, LED Alerts & Auto-Jump

Implemented in `main/app_main.cc` and configurable via `idf.py menuconfig` (`Hong Kong Weather Dashboard (ZECTRIX NOTE 4)`) or the on-device **Settings Menu** (hold `OK` 1.5s):

1. **Storm-Adaptive Refresh Rate:**
   - Normal conditions: polls HKO every **15 minutes** (user-configurable: 10 / 15 / 30 / 60 min).
   - Severe warning active (`WTCSGNL`, `WRAIN`, `WTS`, `WFNTSA`, `WL`, `WTMW`, or Localized Heavy Rain `swt`): automatically shortens polling interval to **5 minutes** (`CONFIG_HKWX_STORM_REFRESH_MIN`).
2. **Warning Signature Change Detection:**
   - Computes a canonical `warning_signature` across all active warning codes and `local_heavy_rain_active` on every sync.
   - When a **new or upgraded** warning is detected:
     - Pulses the onboard green LED (`GPIO3`) **3 times**.
     - If `alert_auto_jump` is enabled, automatically jumps to **Page ① 本區天氣** for Typhoon signals (`TC1`–`TC10`) or **Page ④ 大雨及雷暴區域資訊** for Rainstorm / Thunderstorm / Flooding / Landslip / Localized Heavy Rain alerts.

---

## 4. HKO Open Data Feeds Parsed

All endpoints are fetched over HTTPS (dynamically using `lang=tc` or `lang=en` based on the active UI language) with TLS server certificate verification via ESP-IDF's Mozilla Root CA bundle:

- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=warnsum&lang=tc|en`
- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=warningInfo&lang=tc|en`
- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=swt&lang=tc|en`
- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=rhrread&lang=tc|en`
- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=flw&lang=tc|en`
- `https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=fnd&lang=tc|en`
- `https://www.weather.gov.hk/wxinfo/currwx/tc_list.xml` & `https://www.weather.gov.hk/wxinfo/currwx/hko_tctrack_{id}.xml` (Official HKO Tropical Cyclone track XML)
