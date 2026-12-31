# Flashing & First-Boot Setup Guide (ZECTRIX NOTE 4)

> **CRITICAL HARDWARE WARNING (per [ZECTRIX NOTE 4 Development Guide](https://wiki.zectrix.com/en/software/note4-development-guide)):**
> - This firmware is built **strictly for the monochrome ZECTRIX NOTE 4 Developer Kit (PCB v1.0, ESP32-S3 N16R8, SSD2683 4.2" 400×300 B/W E-Paper)**.
> - Do **NOT** flash it onto the 4-color **NOTE 4C**.
> - **Back up your device's original 16 MB factory firmware before flashing** so you can restore it at any time.

---

## 1. Pre-Built `.bin` Files & Checksums

`release/zectrix-note4-hk-weather-merged.bin` is included directly in this repository and in GitHub Release [`v2.0.0`](https://github.com/Jacksjoke/zectrix-note4-hk-weather/releases/tag/v2.0.0). Verify its integrity anytime from the project root using `shasum -a 256 -c release/SHA256SUMS.txt`.

| File | Source | Flash Offset | Size | SHA-256 |
| :--- | :--- | :---: | ---: | :--- |
| `release/zectrix-note4-hk-weather-merged.bin` | Tracked in Git (`v2.0.0`) | **`0x0`** | `2,044,288` B (1.95 MiB) | `535d1d7a1db331735022bee2b72a3436e0c962fdf88e323396607288a16e52ff` |
| `build/zectrix_hk_weather.bin` | Generated locally via `idf.py build` | `0x10000` | `1,978,752` B (1.89 MiB) | `f1909650dd60e5a508354ea09c0d0c6dd6877edd7cbcffe9117120877e4c82d6` |
| `build/bootloader/bootloader.bin` | Generated locally via `idf.py build` | `0x0` | `21,088` B (20.6 KiB) | `9475145b92ff944ac362254833fef6c44fc08afc4d2a291ab1a892fb7d5a5680` |
| `build/partition_table/partition-table.bin` | Generated locally via `idf.py build` | `0x8000` | `3,072` B (3.0 KiB) | `1edad21a69d0791cb6fe8a4f47ea7c64cfd302031f8db2c9f68cdc9568ca124c` |

> Note: `build/` is gitignored; run `idf.py build` (Option D) if you need the three individual partition `.bin` files.

Flash parameters: `--chip esp32s3 --flash_mode dio --flash_size 16MB --flash_freq 80m`.

---

## 2. Enter USB Download Mode (if needed)

1. Connect ZECTRIX NOTE 4 to your computer with a **data-capable USB-C cable**.
2. Hold the front circular **OK / BOOT (`GPIO0`)** button.
3. Press the recessed **RESET** pinhole on the left side once (or switch power on).
4. Release **OK / BOOT**. The ESP32-S3 USB serial port (`/dev/cu.usbmodem*` on macOS, `/dev/ttyACM0` on Linux, `COMx` on Windows) will appear.

---

## 3. Step 0 — Back Up Original 16 MB Factory Flash (Recommended)

```bash
esptool.py --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 \
  read_flash 0x0 0x1000000 zectrix_note4_factory_backup.bin
```

---

## 4. Flash Firmware

### Option A — Zectrix Browser Firmware Updater (No CLI Tools Needed)
1. Open [https://zectrix.com/en/firmware-updater.html](https://zectrix.com/en/firmware-updater.html) in Chrome or Edge.
2. Connect the NOTE 4 in USB download mode.
3. Select **`release/zectrix-note4-hk-weather-merged.bin`**.
4. Set flash address to **`0x0`** and click Flash.
5. Reset the device once flashing reaches 100%.

### Option B — `esptool.py` (Single Merged Binary)
```bash
esptool.py --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 \
  --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x0 release/zectrix-note4-hk-weather-merged.bin
```

### Option C — `esptool.py` (Individual Partitions)
```bash
esptool.py --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 \
  --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/zectrix_hk_weather.bin
```

### Option D — Rebuild & Flash via ESP-IDF 5.4+
```bash
idf.py set-target esp32s3
idf.py menuconfig   # Optional: pre-set Wi-Fi & default district
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

---

## 5. First-Boot Wi-Fi Setup (2-QR Code + Captive Portal)

If no Wi-Fi credentials were compiled in via `menuconfig`, the NOTE 4 automatically opens its 2-step QR setup screen on first boot:

| ![Wi-Fi QR Setup Portal (TC)](previews/wifi_portal.png) | ![Wi-Fi QR Setup Portal (EN)](previews/en_wifi_portal.png) |
| :---: | :---: |

1. **Scan QR ① (`① 掃碼加入熱點` / `① Scan to Join Wi-Fi`)** with your iPhone or Android camera to join **`ZECTRIX-HK-WX`** (open network) in 1 tap.
2. Thanks to the built-in **Captive Portal DNS (`UDP 53`)**, the bilingual configuration page opens automatically on most phones. If it does not pop up, **scan QR ② (`② 開啟設定網頁` / `② Open Setup Page`)** or open **`http://192.168.4.1`**.
3. Switch between **`繁體中文`** and **`EN`** anytime at the top-right of the setup page (or in the Language selector), tap your nearby **2.4 GHz Wi-Fi** from the live scan list, enter your password (with show/hide toggle), choose your Hong Kong district, and tap **儲存設定並連線 / Save Settings & Connect**.
4. The device saves Wi-Fi, language (`lang=tc` or `lang=en`), and district to NVS, syncs Hong Kong Time (`stdtime.gov.hk` → PCF8563 RTC), fetches live HKO weather data, and renders **① 本區天氣 / ① Local**.

---

## 6. Physical Button Cheat Sheet

| Button | Short Click | Long Press |
| :--- | :--- | :--- |
| **DOWN (`GPIO18`)** | Next page (`① → ② → ③ → ④ → ⑤ → ⑥ → ①`) | **Hold 3.0 s:** Safe shutdown (cuts `GPIO17` battery latch) |
| **UP (`GPIO39`)** | Previous page (`① → ⑥ → ⑤ → ④ → ③ → ② → ①`) | — |
| **OK (`GPIO0`)** | Page ①: Sync · Page ②: Grid ↔ Chart · Page ③: Temp ↔ Rain · Page ④: Map ↔ Details · Page ⑤: Track Map ↔ TC Bulletin / Signal Scale · Page ⑥: Sky-Sea Horizon ↔ 7-Station Tide Map | **Hold 1.5 s:** Open Settings Menu (District, **Language TC/EN**, Refresh, **Idle Auto-Switch 30s/60s/2m/5m/Off**, Alert Auto-Jump, Sync, Wi-Fi QR Portal) |

> **Idle Auto-Switch & Low-Power Light Sleep (`v2.0.0`):** Between updates, the NOTE 4 powers off Wi-Fi and enters ESP32-S3 Light Sleep (waking instantly on any `UP`/`DOWN`/`OK` press). When idle, all 6 pages rotate every **60 seconds** by default (or set **`30 min` refresh + `2–5 min` auto-switch** in Settings for the recommended balanced ~22–30 day battery life). Overnight (`00:00–06:30` HKT), rotation pauses and polling stretches to 60 min unless an active severe HKO warning triggers 5-min storm mode.
