#include "hk_dashboard_ui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "hk_icons.h"
#include "hk_map_data.h"
#include "hk_qrcode.h"
#include "hk_weather_parser.h"

namespace {

constexpr int kHeaderH = 24;
constexpr int kFooterY = 282;

std::string FormatRainRange(const HkDistrictWeather& dw, HkLanguage lang = HkLanguage::kTc) {
    if (!dw.rain_valid) return "--";
    if (dw.rain_maintenance) return lang == HkLanguage::kEn ? "Maint." : "維修";
    char buf[24];
    if (dw.rain_has_min && dw.rain_min_mm != dw.rain_max_mm) {
        std::snprintf(buf, sizeof(buf), "%d-%dmm", dw.rain_min_mm, dw.rain_max_mm);
    } else {
        std::snprintf(buf, sizeof(buf), "%dmm", dw.rain_max_mm);
    }
    return buf;
}

const char* RainstormChipLabel(uint8_t level, HkLanguage lang) {
    if (lang == HkLanguage::kEn) {
        switch (level) {
            case 1: return "Amber Rain";
            case 2: return "Red Rain";
            case 3: return "Black Rain";
            default: return "Rain:None";
        }
    }
    switch (level) {
        case 1: return "黃色暴雨";
        case 2: return "紅色暴雨";
        case 3: return "黑色暴雨";
        default: return "暴雨:無";
    }
}

bool IsHighPsr(const std::string& psr) {
    return psr == "高" || psr == "中高" || psr == "High" || psr == "Medium High";
}

int PsrToLevel4(const std::string& psr) {
    if (psr == "高" || psr == "中高" || psr == "High" || psr == "Medium High") return 4;
    if (psr == "中" || psr == "Medium") return 3;
    if (psr == "中低" || psr == "Medium Low") return 2;
    if (psr == "低" || psr == "Low") return 1;
    return 0;
}

int PsrToLevel5(const std::string& psr) {
    if (psr == "高" || psr == "High") return 5;
    if (psr == "中高" || psr == "Medium High") return 4;
    if (psr == "中" || psr == "Medium") return 3;
    if (psr == "中低" || psr == "Medium Low") return 2;
    if (psr == "低" || psr == "Low") return 1;
    return 0;
}

std::string ShortPsrLabel(const std::string& psr, HkLanguage lang) {
    if (psr.empty()) return "-";
    if (lang == HkLanguage::kEn) {
        if (psr == "High" || psr == "高") return "High";
        if (psr == "Medium High" || psr == "中高") return "M-Hi";
        if (psr == "Medium" || psr == "中") return "Med";
        if (psr == "Medium Low" || psr == "中低") return "M-Lo";
        if (psr == "Low" || psr == "低") return "Low";
        return psr;
    }
    if (psr == "High") return "高";
    if (psr == "Medium High") return "中高";
    if (psr == "Medium") return "中";
    if (psr == "Medium Low") return "中低";
    if (psr == "Low") return "低";
    return psr;
}

const char* CompactDistrictName(int idx, HkLanguage lang) {
    if (lang != HkLanguage::kEn) {
        return GetHkDistrictMeta(idx).hko_name;
    }
    static constexpr const char* kCompactEn[kHkDistrictCount] = {
        "Central&W",
        "Wan Chai",
        "Eastern",
        "Southern",
        "Yau Tsim",
        "S.Shui Po",
        "Kln City",
        "Wong Tai",
        "Kwun Tong",
        "Kwai Ts.",
        "Tsuen Wan",
        "Tuen Mun",
        "Yuen Long",
        "North",
        "Tai Po",
        "Sha Tin",
        "Sai Kung",
        "Islands",
    };
    if (idx < 0 || idx >= kHkDistrictCount) return kCompactEn[4];
    return kCompactEn[idx];
}

// Connect a geographic pin (px, py) to the nearest perimeter point of a pill box
// using a haloed leader line so connectors stay sharp over stippled map land.
void ConnectPinToBox(HkCanvas& c, int px, int py, int bx, int by, int bw, int bh) {
    const int ex = std::clamp(px, bx, bx + bw - 1);
    const int ey = std::clamp(py, by, by + bh - 1);
    if (ex != px || ey != py) {
        c.HaloLine(px, py, ex, ey);
    }
}

// Crisp vector degree ring for hero 42px temperature digits.
void DrawHeroDegreeC(HkCanvas& c, const ZFontView& f16, int x, int y) {
    c.Circle(x + 4, y + 5, 4, true);
    c.Circle(x + 4, y + 5, 3, true);
    c.DrawText(f16, x + 11, y + 1, "C", true);
}

// Ultra-compact 3x5 bitmap digits for tight chart threshold labels (e.g. 30 / 50 / 70).
void DrawMiniDigitsCentered(HkCanvas& c, int cx, int y, const char* digits,
                            bool black = true) {
    static constexpr uint8_t kFont3x5[10][5] = {
        {0b111, 0b101, 0b101, 0b101, 0b111},  // 0
        {0b010, 0b110, 0b010, 0b010, 0b111},  // 1
        {0b111, 0b001, 0b111, 0b100, 0b111},  // 2
        {0b111, 0b001, 0b111, 0b001, 0b111},  // 3
        {0b101, 0b101, 0b111, 0b001, 0b001},  // 4
        {0b111, 0b100, 0b111, 0b001, 0b111},  // 5
        {0b111, 0b100, 0b111, 0b101, 0b111},  // 6
        {0b111, 0b001, 0b010, 0b010, 0b010},  // 7
        {0b111, 0b101, 0b111, 0b101, 0b111},  // 8
        {0b111, 0b101, 0b111, 0b001, 0b111},  // 9
    };
    if (!digits) return;
    int len = 0;
    while (digits[len] != '\0') ++len;
    if (len == 0) return;
    const int total_w = len * 4 - 1;
    int x = cx - total_w / 2;
    for (int i = 0; i < len; ++i) {
        if (digits[i] >= '0' && digits[i] <= '9') {
            const int d = digits[i] - '0';
            for (int r = 0; r < 5; ++r) {
                for (int col = 0; col < 3; ++col) {
                    if ((kFont3x5[d][r] >> (2 - col)) & 1) {
                        c.Pixel(x + col, y + r, black);
                    }
                }
            }
        }
        x += 4;
    }
}

std::string HeaderAlertTag(const HkWeatherData* wx, HkLanguage lang) {
    if (!wx) return "";
    if (wx->typhoon_signal > 0) {
        char buf[12];
        std::snprintf(buf, sizeof(buf), "T%u", static_cast<unsigned>(wx->typhoon_signal));
        return buf;
    }
    if (lang == HkLanguage::kEn) {
        if (wx->rainstorm_level == 3) return "BLK";
        if (wx->rainstorm_level == 2) return "RED";
        if (wx->rainstorm_level == 1) return "AMB";
        if (wx->nt_flood_active) return "FLD";
        if (wx->local_heavy_rain_active) return "RAIN";
        if (wx->thunderstorm_active) return "STM";
        if (!wx->warnings.empty()) return "WRN";
        return "";
    }
    if (wx->rainstorm_level == 3) return "黑雨";
    if (wx->rainstorm_level == 2) return "紅雨";
    if (wx->rainstorm_level == 1) return "黃雨";
    if (wx->nt_flood_active) return "水浸";
    if (wx->local_heavy_rain_active) return "大雨";
    if (wx->thunderstorm_active) return "雷暴";
    if (!wx->warnings.empty()) return "警";
    return "";
}

}  // namespace

void HkDashboardUi::DrawHeader(HkCanvas& c, const char* title,
                               const HkDeviceStatus& dev,
                               const std::string& wx_time,
                               const HkWeatherData* wx) const {
    c.FillRect(0, 0, HkCanvas::kWidth, kHeaderH, true);

    // Right status cluster: Battery + % | Time | Wi-Fi | Active HKO Warning Chip
    int rx = HkCanvas::kWidth - 6;

    if (dev.battery_valid) {
        char bat[12];
        std::snprintf(bat, sizeof(bat), "%u%%", static_cast<unsigned>(dev.battery_percent));
        const int bw = c.MeasureText(fonts_.f12, bat);
        c.DrawText(fonts_.f12, rx - bw, 5, bat, false);
        rx -= (bw + 24);
        hk_icons::DrawBatteryIcon(c, rx, 6, dev.battery_percent, dev.charging, true, false);
        rx -= 8;
    } else {
        rx -= 22;
        hk_icons::DrawBatteryIcon(c, rx, 6, 0, dev.charging, false, false);
        rx -= 8;
    }

    const std::string& shown_time =
        (dev.time_valid && !dev.clock_hhmm.empty() && dev.clock_hhmm != "--:--")
            ? dev.clock_hhmm
            : (!wx_time.empty() ? wx_time : "--:--");
    const int tw = c.MeasureText(fonts_.f12, shown_time.c_str());
    c.DrawText(fonts_.f12, rx - tw, 5, shown_time.c_str(), false);
    rx -= (tw + 18);

    hk_icons::DrawWifiIcon(c, rx, 6, dev.wifi_connected, dev.wifi_rssi, false);
    rx -= 6;

    const std::string alert_tag = HeaderAlertTag(wx, dev.language);
    if (!alert_tag.empty()) {
        const int aw = c.MeasureText(fonts_.f12, alert_tag.c_str());
        const int pill_w = aw + 18;
        rx -= pill_w;
        c.FillRoundRect(rx, 4, pill_w, 16, 3, false);
        hk_icons::DrawWarningTriangle(c, rx + 7, 12, 10, true);
        c.DrawText(fonts_.f12, rx + 14, 5, alert_tag.c_str(), true);
        rx -= 6;
    }

    const int max_title_w = std::max(120, rx - 8);
    c.DrawTextTruncated(fonts_.f14, 6, 4, max_title_w, title, false);
}

void HkDashboardUi::DrawBottomNav(HkCanvas& c, HkPage active,
                                  const char* ok_hint, HkLanguage lang) const {
    c.HLine(0, kFooterY, HkCanvas::kWidth, true);

    static constexpr const char* kTabsTc[5] = {
        "①本區",
        "②九天",
        "③十八區",
        "④大雨雷暴",
        "⑤日出落",
    };
    static constexpr const char* kTabsEn[5] = {
        "①Local",
        "②9-Day",
        "③18Dist",
        "④Storm",
        "⑤Sun",
    };
    const char* const* tabs = (lang == HkLanguage::kEn) ? kTabsEn : kTabsTc;

    int x = 4;
    for (int i = 0; i < 5; ++i) {
        const bool is_active = (static_cast<int>(active) == i);
        const int tw = c.MeasureText(fonts_.f12, tabs[i]);
        const int pill_w = tw + 6;
        if (is_active) {
            c.FillRoundRect(x, kFooterY + 2, pill_w, 15, 3, true);
            c.DrawText(fonts_.f12, x + 3, kFooterY + 3, tabs[i], false);
        } else {
            c.DrawText(fonts_.f12, x + 3, kFooterY + 3, tabs[i], true);
        }
        x += pill_w + 1;
        if (i < 4) {
            // Crisp compact vector chevron connector (›)
            const int cy = kFooterY + 9;
            c.Line(x, cy - 3, x + 3, cy, true);
            c.Line(x + 3, cy, x, cy + 3, true);
            x += 5;
        }
    }

    if (ok_hint && ok_hint[0] != '\0') {
        // Strip leading bullet UTF-8 "●" if passed, and render crisp hardware [OK] keycap
        const char* label = ok_hint;
        if (static_cast<unsigned char>(label[0]) == 0xE2 &&
            static_cast<unsigned char>(label[1]) == 0x97 &&
            static_cast<unsigned char>(label[2]) == 0x8F) {
            label += 3;
        }
        const int lw = c.MeasureText(fonts_.f12, label);
        const int rx = HkCanvas::kWidth - 4;
        c.DrawText(fonts_.f12, rx - lw, kFooterY + 3, label, true);
        // Compact rounded [OK] pill keycap matching physical front OK button
        const int cap_w = 22;
        const int cap_x = rx - lw - cap_w - 3;
        c.RoundRect(cap_x, kFooterY + 2, cap_w, 15, 3, true);
        c.DrawTextCentered(fonts_.f12, cap_x + cap_w / 2, kFooterY + 3, "OK", true);
    }
}

void HkDashboardUi::DrawHkCoastBase(HkCanvas& c, const HkMapViewport& vp,
                                    bool shade_land) const {
    size_t poly_count = 0;
    const HkGeoPolygon* polys = GetHkCoastPolygons(&poly_count);
    std::vector<HkPoint> pts;
    std::vector<HkPoint> shadow_pts;
    for (size_t p = 0; p < poly_count; ++p) {
        pts.resize(polys[p].count);
        shadow_pts.resize(polys[p].count);
        for (size_t i = 0; i < polys[p].count; ++i) {
            ProjectHkPoint(vp, polys[p].points[i].lon, polys[p].points[i].lat,
                           &pts[i].x, &pts[i].y);
            shadow_pts[i] = {pts[i].x + 1, pts[i].y + 1};
        }
        // Subtle 1px SE coastal relief shadow for crisp cartographic island pop
        c.DrawPolyline(shadow_pts.data(), shadow_pts.size(), true, true);
        if (polys[p].filled) {
            c.FillPolygon(pts.data(), pts.size(), false);
            if (shade_land) {
                c.FillPolygonDither(pts.data(), pts.size(), HkDitherMode::kSparse12);
            }
        }
        c.DrawPolyline(pts.data(), pts.size(), true, true);
    }
}

void HkDashboardUi::RenderPage(HkCanvas& c, const HkWeatherData& wx,
                               const HkDeviceStatus& dev,
                               const HkUiState& ui) const {
    c.Clear(true);
    switch (ui.current_page) {
        case HkPage::kLocalWeather:
            RenderPage1Local(c, wx, dev);
            break;
        case HkPage::kNineDayForecast:
            RenderPage2NineDay(c, wx, dev, ui.fnd_chart_mode);
            break;
        case HkPage::kDistrictMap:
            RenderPage3DistrictMap(c, wx, dev, ui.map_rainfall_mode);
            break;
        case HkPage::kHeavyRainThunder:
            RenderPage4HeavyRainThunder(c, wx, dev, ui.storm_detail_mode);
            break;
        case HkPage::kSunTimes:
            RenderPage5SunTimes(c, wx, dev, ui.sun_tomorrow_mode);
            break;
        default:
            RenderPage1Local(c, wx, dev);
            break;
    }

    if (!ui.toast_message.empty()) {
        const int tw = c.MeasureText(fonts_.f12, ui.toast_message.c_str());
        const int bw = std::min(HkCanvas::kWidth - 24, tw + 20);
        const int bx = (HkCanvas::kWidth - bw) / 2;
        const int by = kFooterY - 22;
        c.FillRoundRect(bx, by, bw, 18, 4, true);
        c.DrawTextCentered(fonts_.f12, HkCanvas::kWidth / 2, by + 2,
                           ui.toast_message.c_str(), false);
    }
}

// ============================================================================
// Page ①: 本區天氣 (Local District Weather)
// ============================================================================
void HkDashboardUi::RenderPage1Local(HkCanvas& c, const HkWeatherData& wx,
                                     const HkDeviceStatus& dev) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const int d_idx = std::clamp<int>(dev.home_district, 0, kHkDistrictCount - 1);
    const HkDistrictWeather& dw = wx.districts[d_idx];

    std::string header = std::string(en ? "① Local · " : "① 本區天氣 · ") +
                         DistrictDisplayName(d_idx, lang);
    DrawHeader(c, header.c_str(), dev, wx.rhrread_update_time, &wx);

    if (!wx.has_rhrread && !wx.has_flw) {
        c.RoundRect(20, 72, 360, 148, 6, true);
        c.DrawTextCentered(fonts_.f16, 200, 102,
                           en ? "Waiting for Hong Kong Observatory" : "正在等待香港天文台數據",
                           true);
        const char* err = wx.last_error.empty()
                              ? (en ? "Press OK to sync, or hold OK for Settings"
                                    : "按 OK 手動更新，或長按 OK 進入設定")
                              : wx.last_error.c_str();
        c.DrawTextCentered(fonts_.f14, 200, 136, err, true);
        c.DrawTextCentered(fonts_.f12, 200, 170,
                           en ? "Source: Hong Kong Observatory Open Data API (HKO)"
                              : "資料來源：香港天文台開放數據 API (HKO)",
                           true);
        DrawBottomNav(c, HkPage::kLocalWeather, en ? "Sync" : "更新", lang);
        return;
    }

    // --- Hero Zone (y = 28..128) ---
    hk_icons::DrawWeatherIcon(c, 16, 30, 58, wx.primary_icon);
    const char* icon_lbl = hk_icons::HkoIconLabel(wx.primary_icon, lang);
    const ZFontView& icon_font =
        (en && c.MeasureText(fonts_.f14, icon_lbl) > 84) ? fonts_.f12 : fonts_.f14;
    c.DrawTextCentered(icon_font, 45, en && &icon_font == &fonts_.f12 ? 93 : 92, icon_lbl, true);
    if (!wx.rhrread_update_date.empty() || !wx.rhrread_update_time.empty()) {
        std::string upd = wx.rhrread_update_date + " " + wx.rhrread_update_time;
        c.DrawTextCentered(fonts_.f12, 45, 112, upd.c_str(), true);
    }

    // Center: Giant Temperature with crisp vector °C + Station + Tomorrow Range
    char temp_buf[16];
    if (dw.temp_valid) {
        std::snprintf(temp_buf, sizeof(temp_buf), "%d", dw.temp_c);
    } else {
        std::snprintf(temp_buf, sizeof(temp_buf), "--");
    }
    const int tw = c.DrawText(fonts_.num42, 96, 34, temp_buf, true);
    DrawHeroDegreeC(c, fonts_.f16, 96 + tw + 4, 40);

    std::string st_line = std::string(en ? "Stn: " : "測站：") +
                          (dw.temp_station.empty() ? DistrictPrimaryStation(d_idx, lang)
                                                   : dw.temp_station);
    c.DrawTextTruncated(fonts_.f12, 96, 90, 148, st_line.c_str(), true);

    if (wx.has_fnd && wx.forecast[0].valid) {
        char range_buf[36];
        std::snprintf(range_buf, sizeof(range_buf), en ? "Tmr %d–%d°C" : "明日 %d–%d°C",
                      wx.forecast[0].min_temp, wx.forecast[0].max_temp);
        const int rw = c.DrawText(fonts_.f12, 96, 110, range_buf, true);
        const int psr_lvl = PsrToLevel4(wx.forecast[0].psr);
        if (psr_lvl > 0) {
            const int bar_x = 96 + rw + 6;
            hk_icons::DrawPsrBars(c, bar_x, 112, psr_lvl, true);
            const std::string psr_s = ShortPsrLabel(wx.forecast[0].psr, lang);
            std::string pt = en ? psr_s : ("雨" + psr_s);
            c.DrawTextTruncated(fonts_.f12, bar_x + 16, 110, 245 - (bar_x + 16), pt.c_str(), true);
        }
    }

    // Right: Telemetry Instrument Card with Micro-Gauges (x = 248..394, y = 29..126)
    constexpr int kTelX = 248;
    constexpr int kTelW = 146;
    c.RoundRect(kTelX, 29, kTelW, 97, 4, true);
    c.HLine(kTelX, 61, kTelW, true);
    c.HLine(kTelX, 94, kTelW, true);

    // Row 1: Relative Humidity + 0..100% progress bar
    hk_icons::DrawMetricIcon(c, kTelX + 6, 34, 0, true);
    c.DrawText(fonts_.f12, kTelX + 19, 32, en ? "Humidity" : "相對濕度", true);
    char hum_buf[16];
    if (wx.humidity_valid) std::snprintf(hum_buf, sizeof(hum_buf), "%d%%", wx.humidity_percent);
    else std::snprintf(hum_buf, sizeof(hum_buf), "--%%");
    c.DrawTextRight(fonts_.f14, kTelX + kTelW - 7, 31, hum_buf, true);
    {
        const int bx = kTelX + 7, by = 51, bw = kTelW - 14, bh = 5;
        c.RoundRect(bx, by, bw, bh, 2, true);
        c.VLine(bx + bw / 2, by - 1, bh + 2, true);  // 50% midpoint tick
        if (wx.humidity_valid) {
            const int pct = std::clamp(wx.humidity_percent, 0, 100);
            const int fw = (pct * (bw - 2) + 50) / 100;
            if (fw > 0) c.FillRect(bx + 1, by + 1, fw, bh - 2, true);
        }
    }

    // Row 2: Local 60-min Rainfall + 0..70mm HKO threshold gauge (30 / 50mm ticks)
    hk_icons::DrawMetricIcon(c, kTelX + 6, 66, 1, true);
    c.DrawText(fonts_.f12, kTelX + 19, 64, en ? "Rain (1h)" : "本區雨量", true);
    c.DrawTextRight(fonts_.f12, kTelX + kTelW - 7, 65, FormatRainRange(dw, lang).c_str(), true);
    {
        const int bx = kTelX + 7, by = 83, bw = kTelW - 14, bh = 5;
        c.RoundRect(bx, by, bw, bh, 2, true);
        // Subtle threshold ticks at 30mm (Amber) and 50mm (Red) out of 70mm full-scale
        c.VLine(bx + (30 * bw) / 70, by - 1, bh + 2, true);
        c.VLine(bx + (50 * bw) / 70, by - 1, bh + 2, true);
        if (dw.rain_valid && !dw.rain_maintenance && dw.rain_max_mm > 0) {
            const int capped = std::min(70, dw.rain_max_mm);
            const int fw = std::max(2, (capped * (bw - 2)) / 70);
            c.FillRect(bx + 1, by + 1, fw, bh - 2, true);
        }
    }

    // Row 3: UV Index + 11-segment scale bar
    hk_icons::DrawMetricIcon(c, kTelX + 6, 99, 2, true);
    c.DrawText(fonts_.f12, kTelX + 19, 97, en ? "UV" : "紫外線", true);
    char uv_buf[24];
    if (wx.uv_valid) {
        std::snprintf(uv_buf, sizeof(uv_buf), "%.0f %s", wx.uv_value, wx.uv_desc.c_str());
    } else {
        std::snprintf(uv_buf, sizeof(uv_buf), en ? "0 (Night)" : "無 (夜間)");
    }
    c.DrawTextRight(fonts_.f12, kTelX + kTelW - 7, 97, uv_buf, true);
    {
        const int bx = kTelX + 7, by = 115;
        const int filled_segs =
            wx.uv_valid ? std::clamp(static_cast<int>(std::lround(wx.uv_value)), 0, 11) : 0;
        for (int s = 0; s < 11; ++s) {
            const int sx = bx + s * 12;
            if (s < filled_segs) {
                c.FillRect(sx, by, 10, 5, true);
            } else {
                c.Rect(sx, by, 10, 5, true);
            }
        }
    }

    // --- Active HKO Warning Signals Strip (y = 132..163) ---
    if (!wx.warnings.empty()) {
        // Dedicated HKO graphical warning emblems bar (up to 4 active signals)
        c.RoundRect(6, 131, 388, 30, 4, true);
        c.FillRect(7, 132, 18, 28, true);
        hk_icons::DrawWarningTriangle(c, 16, 146, 12, false);

        const size_t total = wx.warnings.size();
        const size_t shown = std::min<size_t>(total, 4);
        const int avail_x = 29;
        const int avail_w = 362;
        const int slot_w = avail_w / static_cast<int>(shown);

        for (size_t i = 0; i < shown; ++i) {
            const auto& w = wx.warnings[i];
            const std::string lbl = hk_weather::WarningShortLabel(w.key, w.code, w.name, lang);
            const int sx = avail_x + static_cast<int>(i) * slot_w;
            if (i > 0) {
                c.DashedVLine(sx - 2, 134, 24, 2, 2, true);
            }
            hk_icons::DrawHkoWarningIcon(c, sx, 134, 24, w.key.c_str(), w.code.c_str());

            const int tx = sx + 26;
            const int max_tw = std::max(36, slot_w - 27);
            if (shown <= 2) {
                // Spacious 1-2 signal layout: show full label + update time
                c.DrawTextTruncated(fonts_.f14, tx, 133, max_tw, lbl.c_str(), true);
                std::string meta_txt = !w.update_time.empty()
                                           ? ((en ? "Active " : "生效 ") + w.update_time)
                                           : w.name;
                c.DrawTextTruncated(fonts_.f12, tx, 149, max_tw, meta_txt.c_str(), true);
            } else {
                // Compact 3-4 signal layout: crisp label beside official emblem
                c.DrawTextTruncated(fonts_.f12, tx, 140, max_tw, lbl.c_str(), true);
            }
        }
    } else if (!wx.rhrread_warnings.empty() || !wx.special_tips.empty()) {
        std::string alert_banner = !wx.rhrread_warnings.empty()
                                       ? wx.rhrread_warnings[0]
                                       : (std::string(en ? "Special Tip: " : "特別提示：") +
                                          wx.special_tips[0].desc);
        c.FillRoundRect(6, 133, 388, 26, 4, true);
        hk_icons::DrawWarningTriangle(c, 19, 146, 13, false);
        c.DrawTextTruncated(fonts_.f14, 30, 138, 358, alert_banner.c_str(), false);
    } else {
        c.RoundRect(6, 133, 388, 26, 4, true);
        hk_icons::DrawShieldCheck(c, 13, 140, true);
        c.DrawText(fonts_.f12, 28, 140,
                   en ? "HKO Warnings: None in force" : "天文台警告：現時沒有生效警告", true);
        if (!wx.rainfall_window.empty()) {
            std::string rw = (en ? "Rain " : "雨量時段 ") + wx.rainfall_window;
            c.DrawTextRight(fonts_.f12, 386, 140, rw.c_str(), true);
        }
    }

    // --- Local Weather Forecast Panel (flw + TC/Storm priority, y = 165..278) ---
    c.RoundRect(6, 165, 388, 113, 4, true);
    c.FillRect(11, 170, 3, 12, true);
    c.HLine(6, 186, 388, true);

    const bool show_tc =
        (wx.typhoon_signal > 0) && (!wx.flw_tc_info.empty() || !wx.tc_messages.empty());
    const char* period =
        show_tc
            ? (en ? "Tropical Cyclone & Forecast" : "熱帶氣旋及本港天氣預測")
            : (wx.flw_period.empty() ? (en ? "Local Weather Forecast" : "本港地區天氣預測")
                                     : wx.flw_period.c_str());
    c.DrawTextTruncated(fonts_.f12, 18, 169, 250, period, true);
    std::string right_meta;
    if (dev.storm_fast_poll_active || wx.severe_warning_active) {
        right_meta = en ? "5m Alert Poll" : "高頻5分更新";
        if (!wx.flw_update_time.empty()) right_meta += " · " + wx.flw_update_time;
    } else if (!wx.flw_update_time.empty()) {
        right_meta = (en ? "Issued " : "發布 ") + wx.flw_update_time;
    }
    if (!right_meta.empty()) {
        c.DrawTextRight(fonts_.f12, 388, 169, right_meta.c_str(), true);
    }

    const std::string desc = show_tc
                                 ? (!wx.flw_tc_info.empty() ? wx.flw_tc_info : wx.tc_messages[0])
                                 : (!wx.flw_desc.empty()
                                        ? wx.flw_desc
                                        : (!wx.flw_general_situation.empty()
                                               ? wx.flw_general_situation
                                               : (en ? "Local weather forecast unavailable."
                                                     : "暫未取得本港天氣預測詳情。")));
    c.DrawTextWrapped(fonts_.f14, 12, 190, 376, 3, 2, desc.c_str(), true);

    const std::string bottom_line =
        show_tc && !wx.flw_desc.empty()
            ? ((en ? "Forecast: " : "預測：") + wx.flw_desc)
            : (!wx.flw_outlook.empty() ? ((en ? "Outlook: " : "展望：") + wx.flw_outlook) : "");
    if (!bottom_line.empty()) {
        c.DashedHLine(12, 245, 376, 3, 2, true);
        c.DrawTextWrapped(fonts_.f12, 12, 248, 376, 2, 1, bottom_line.c_str(), true);
    }

    DrawBottomNav(c, HkPage::kLocalWeather, en ? "Sync" : "更新", lang);
}

// ============================================================================
// Page ②: 九天預報 (9-Day Weather Forecast)
// ============================================================================
void HkDashboardUi::RenderPage2NineDay(HkCanvas& c, const HkWeatherData& wx,
                                       const HkDeviceStatus& dev,
                                       bool chart_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const char* title =
        en ? (chart_mode ? "② 9-Day · Temp Trend" : "② 9-Day · Overview")
           : (chart_mode ? "② 九天預報 · 氣溫走勢" : "② 九天預報 · 全覽");
    DrawHeader(c, title, dev, wx.fnd_update_time, &wx);

    if (!wx.has_fnd) {
        c.RoundRect(20, 80, 360, 120, 6, true);
        c.DrawTextCentered(fonts_.f16, 200, 118,
                           en ? "9-Day Forecast Unavailable" : "暫未取得九天天氣預報", true);
        c.DrawTextCentered(fonts_.f12, 200, 152,
                           en ? "Check Wi-Fi or press OK on Page 1 to sync"
                              : "請檢查 Wi-Fi 連線或返回主頁按 OK 更新",
                           true);
        DrawBottomNav(c, HkPage::kNineDayForecast, en ? "Trend" : "走勢", lang);
        return;
    }

    int lo_temp = 99;
    int hi_temp = -99;
    for (int i = 0; i < kHkForecastDays; ++i) {
        if (!wx.forecast[i].valid) continue;
        lo_temp = std::min(lo_temp, wx.forecast[i].min_temp);
        hi_temp = std::max(hi_temp, wx.forecast[i].max_temp);
    }
    if (lo_temp > hi_temp) {
        lo_temp = 15;
        hi_temp = 30;
    }

    if (!chart_mode) {
        // --- Mode 0: 3 x 3 All-9-Days Card Grid with Proportional Temp Bars ---
        char bar_left[64];
        std::snprintf(bar_left, sizeof(bar_left),
                      en ? "9-Day Range %d–%d°C" : "未來九日氣溫 %d–%d°C", lo_temp, hi_temp);
        c.DrawText(fonts_.f12, 6, 27, bar_left, true);
        if (!wx.fnd_update_time.empty()) {
            std::string rt =
                en ? ("HKO " + wx.fnd_update_time + "  [Bar: Rel. Temp]")
                   : ("天文台 " + wx.fnd_update_time + " 更新  [條:九日相對溫幅]");
            c.DrawTextRight(fonts_.f12, 394, 27, rt.c_str(), true);
        }

        constexpr int kCols = 3;
        constexpr int kCardW = 128;
        constexpr int kCardH = 75;
        constexpr int kGapX = 4;
        constexpr int kGapY = 3;
        constexpr int kStartX = 4;
        constexpr int kStartY = 44;
        const int temp_span = std::max(1, hi_temp - lo_temp);

        for (int i = 0; i < kHkForecastDays; ++i) {
            const int col = i % kCols;
            const int row = i / kCols;
            const int cx = kStartX + col * (kCardW + kGapX);
            const int cy = kStartY + row * (kCardH + kGapY);
            const HkForecastDay& day = wx.forecast[i];

            c.RoundRect(cx, cy, kCardW, kCardH, 4, true);
            if (!day.valid) continue;

            // Card Header Strip: Day 1 (Tomorrow) inverted dark bar; Days 2..9 crisp accent
            const bool is_first = (i == 0);
            if (is_first) {
                c.FillRect(cx + 1, cy + 1, kCardW - 2, 16, true);
            } else {
                c.FillRect(cx + 4, cy + 4, 2, 10, true);
                c.HLine(cx, cy + 17, kCardW, true);
            }

            std::string dhead = day.date_short + " " + day.week_short;
            c.DrawText(fonts_.f12, cx + (is_first ? 6 : 9), cy + 2, dhead.c_str(), !is_first);

            // Visual 4-bar PSR indicator + compact label
            const int psr_lvl = PsrToLevel4(day.psr);
            const std::string psr_txt = ShortPsrLabel(day.psr, lang);
            const int pw = c.MeasureText(fonts_.f12, psr_txt.c_str());
            if (!is_first && IsHighPsr(day.psr)) {
                const int badge_w = pw + 20;
                c.FillRoundRect(cx + kCardW - badge_w - 3, cy + 2, badge_w, 14, 2, true);
                hk_icons::DrawPsrBars(c, cx + kCardW - badge_w, cy + 4, psr_lvl, false);
                c.DrawText(fonts_.f12, cx + kCardW - pw - 5, cy + 2, psr_txt.c_str(), false);
            } else {
                c.DrawTextRight(fonts_.f12, cx + kCardW - 4, cy + 2, psr_txt.c_str(), !is_first);
                if (psr_lvl > 0) {
                    hk_icons::DrawPsrBars(c, cx + kCardW - pw - 19, cy + 4, psr_lvl, !is_first);
                }
            }

            // Middle: 26x26 Weather Icon + Temperature & RH
            hk_icons::DrawWeatherIcon(c, cx + 4, cy + 20, 26, day.forecast_icon);

            char tbuf[20];
            std::snprintf(tbuf, sizeof(tbuf), "%d–%d°", day.min_temp, day.max_temp);
            c.DrawText(fonts_.f16, cx + 35, cy + 19, tbuf, true);

            char rhbuf[24];
            std::snprintf(rhbuf, sizeof(rhbuf), en ? "RH %d–%d%%" : "濕 %d–%d%%",
                          day.min_rh, day.max_rh);
            c.DrawText(fonts_.f12, cx + 35, cy + 36, rhbuf, true);

            // Proportional 9-day temperature range bar (Apple/Braun-style E-Ink range bar)
            {
                const int bx = cx + 6;
                const int by = cy + 50;
                const int bw = kCardW - 12;
                c.RoundRect(bx, by, bw, 5, 2, true);
                const int x0 = ((day.min_temp - lo_temp) * (bw - 4)) / temp_span;
                const int x1 = ((day.max_temp - lo_temp) * (bw - 4)) / temp_span;
                const int seg_w = std::max(6, x1 - x0 + 2);
                const int seg_x = std::clamp(bx + 1 + x0, bx + 1, bx + bw - 1 - seg_w);
                c.FillRect(seg_x, by + 1, seg_w, 3, true);
            }

            // Bottom: Compact Weather Summary
            c.DrawTextTruncated(fonts_.f12, cx + 6, cy + 58, kCardW - 12,
                                day.summary.c_str(), true);
        }
        DrawBottomNav(c, HkPage::kNineDayForecast, en ? "Trend" : "走勢", lang);
    } else {
        // --- Mode 1: 9-Day Hatched Spline Temp Chart + PSR Bars + General Situation ---
        c.RoundRect(6, 27, 388, 158, 4, true);
        c.FillRect(11, 31, 3, 11, true);
        c.DrawText(fonts_.f12, 18, 30,
                   en ? "9-Day Temp (°C) & Rain" : "九天氣溫走勢 (°C) 與降雨機率", true);

        // Compact legend top-right: ●Hi ○Lo ▨Rng ▮PSR
        if (en) {
            c.FillCircle(232, 36, 3, true);
            c.DrawText(fonts_.f12, 238, 30, "Hi", true);
            c.Circle(262, 36, 3, true);
            c.DrawText(fonts_.f12, 268, 30, "Lo", true);
            c.Rect(292, 32, 9, 9, true);
            c.FillDitherRect(293, 33, 7, 7, HkDitherMode::kHatchDiag);
            c.DrawText(fonts_.f12, 304, 30, "Span", true);
            c.FillRect(344, 33, 4, 8, true);
            c.DrawText(fonts_.f12, 351, 30, "PSR", true);
        } else {
            c.FillCircle(216, 36, 3, true);
            c.DrawText(fonts_.f12, 222, 30, "最高", true);
            c.Circle(256, 36, 3, true);
            c.DrawText(fonts_.f12, 262, 30, "最低", true);
            c.Rect(294, 32, 9, 9, true);
            c.FillDitherRect(295, 33, 7, 7, HkDitherMode::kHatchDiag);
            c.DrawText(fonts_.f12, 306, 30, "溫差", true);
            c.FillRect(338, 33, 4, 8, true);
            c.DrawText(fonts_.f12, 345, 30, "雨率", true);
        }

        const int axis_x = 37;
        const int plot_l = 52;
        const int plot_r = 376;
        const int plot_t = 58;
        const int plot_b = 120;
        const int t_min = lo_temp - 1;
        const int t_max = std::max(hi_temp + 1, t_min + 4);
        const int t_mid = (t_min + t_max) / 2;

        auto map_y = [&](int t) -> int {
            const float ratio = static_cast<float>(t - t_min) / static_cast<float>(t_max - t_min);
            return plot_b - static_cast<int>(std::lround(ratio * (plot_b - plot_t)));
        };

        // Crisp Y-axis + 3 temperature scale ticks + faint horizontal gridlines
        c.VLine(axis_x, plot_t - 4, plot_b - plot_t + 8, true);
        const int y_ticks[3] = {t_max, t_mid, t_min};
        for (int ti = 0; ti < 3; ++ti) {
            const int gy = map_y(y_ticks[ti]);
            c.HLine(axis_x - 3, gy, 3, true);
            c.DashedHLine(axis_x + 2, gy, 386 - (axis_x + 2), 1, 5, true);
            char ybuf[10];
            std::snprintf(ybuf, sizeof(ybuf), "%d°", y_ticks[ti]);
            c.DrawTextRight(fonts_.f12, axis_x - 4, gy - 6, ybuf, true);
        }

        std::array<HkPoint, kHkForecastDays> hi_pts = {};
        std::array<HkPoint, kHkForecastDays> lo_pts = {};
        for (int i = 0; i < kHkForecastDays; ++i) {
            const int px = plot_l + (plot_r - plot_l) * i / (kHkForecastDays - 1);
            hi_pts[i] = {px, map_y(wx.forecast[i].max_temp)};
            lo_pts[i] = {px, map_y(wx.forecast[i].min_temp)};
            // Very subtle vertical day guide
            c.DashedVLine(px, plot_t, plot_b - plot_t, 1, 7, true);
        }

        // Hatched diurnal temperature swing band between Max and Min curves
        c.FillBandBetween(hi_pts.data(), lo_pts.data(), kHkForecastDays,
                          HkDitherMode::kHatchWide);

        // Smooth Catmull-Rom curves (2px bold Max, 1px crisp Min)
        c.DrawSmoothCurve(hi_pts.data(), kHkForecastDays, 2, true);
        c.DrawSmoothCurve(lo_pts.data(), kHkForecastDays, 1, true);

        // Horizontal axis divider & crisp PSR baseline
        c.HLine(axis_x, 141, 387 - axis_x, true);
        c.HLine(axis_x, 156, 387 - axis_x, true);
        c.DrawTextRight(fonts_.f12, axis_x - 3, 143, en ? "PSR" : "雨率", true);

        // Identify first weekly hottest peak & coolest trough to accent cleanly
        int peak_idx = -1;
        int trough_idx = -1;
        for (int i = 0; i < kHkForecastDays; ++i) {
            if (!wx.forecast[i].valid) continue;
            if (peak_idx < 0 && wx.forecast[i].max_temp == hi_temp) peak_idx = i;
            if (trough_idx < 0 && wx.forecast[i].min_temp == lo_temp) trough_idx = i;
        }

        for (int i = 0; i < kHkForecastDays; ++i) {
            if (!wx.forecast[i].valid) continue;
            const int px = hi_pts[i].x;

            // Haloed data points so markers pop cleanly over the hatched range band
            c.FillCircle(px, hi_pts[i].y, 4, false);
            c.FillCircle(px, hi_pts[i].y, 3, true);

            c.FillCircle(px, lo_pts[i].y, 4, false);
            c.Circle(px, lo_pts[i].y, 3, true);
            c.FillCircle(px, lo_pts[i].y, 2, false);

            char hb[8], lb[8];
            std::snprintf(hb, sizeof(hb), "%d°", wx.forecast[i].max_temp);
            std::snprintf(lb, sizeof(lb), "%d°", wx.forecast[i].min_temp);
            const int hw = c.MeasureText(fonts_.f12, hb);
            const int lw = c.MeasureText(fonts_.f12, lb);
            const int hy = std::max(44, hi_pts[i].y - 16);
            const int ly = std::min(126, lo_pts[i].y + 5);
            if (i == peak_idx && hi_temp > lo_temp) {
                c.FillRoundRect(px - hw / 2 - 3, hy - 1, hw + 6, 13, 2, true);
                c.DrawTextCentered(fonts_.f12, px, hy, hb, false);
            } else {
                c.FillRect(px - hw / 2 - 1, hy, hw + 2, 12, false);
                c.DrawTextCentered(fonts_.f12, px, hy, hb, true);
            }
            if (i == trough_idx && hi_temp > lo_temp) {
                c.FillRoundRect(px - lw / 2 - 3, ly - 1, lw + 6, 13, 2, false);
                c.RoundRect(px - lw / 2 - 3, ly - 1, lw + 6, 13, 2, true);
                c.DrawTextCentered(fonts_.f12, px, ly, lb, true);
            } else {
                c.FillRect(px - lw / 2 - 1, ly, lw + 2, 12, false);
                c.DrawTextCentered(fonts_.f12, px, ly, lb, true);
            }

            // Aligned PSR rain-probability column bar anchored cleanly to baseline y=156
            const int score = PsrToLevel5(wx.forecast[i].psr);
            const int bar_h = std::max(3, score * 2 + 1);  // 3..11 px
            const int bar_w = 14;
            const int bx = px - bar_w / 2;
            const int by = 156 - bar_h;
            if (score >= 4) {
                c.FillRect(bx, by, bar_w, bar_h, true);
            } else if (score >= 3) {
                c.Rect(bx, by, bar_w, bar_h, true);
                c.FillDitherRect(bx + 1, by + 1, bar_w - 2, bar_h - 2, HkDitherMode::kHatchDiag);
            } else {
                c.Rect(bx, by, bar_w, bar_h, true);
            }

            // X-axis weekday + compact date
            c.DrawTextCentered(fonts_.f12, px, 158, wx.forecast[i].week_short.c_str(), true);
            c.DrawTextCentered(fonts_.f12, px, 171, wx.forecast[i].date_short.c_str(), true);
        }

        // Bottom General Situation Box (y = 189..279)
        c.RoundRect(6, 189, 388, 90, 4, true);
        c.FillRect(11, 193, 3, 11, true);
        c.HLine(6, 208, 388, true);
        c.DrawText(fonts_.f12, 18, 192, en ? "General Situation" : "九天天氣概況", true);
        if (wx.forecast[0].valid && !wx.forecast[0].wind.empty()) {
            std::string w0 = (en ? "Tmr Wind: " : "明日風勢：") + wx.forecast[0].wind;
            const int wx0 = en ? 132 : 108;
            c.DrawTextTruncated(fonts_.f12, wx0, 192, 388 - wx0, w0.c_str(), true);
        }
        const std::string& sit = !wx.fnd_general_situation.empty()
                                     ? wx.fnd_general_situation
                                     : (en ? "General situation unavailable." : "暫未提供天氣概況。");
        c.DrawTextWrapped(fonts_.f14, 12, 212, 376, 3, 2, sit.c_str(), true);

        DrawBottomNav(c, HkPage::kNineDayForecast, en ? "Grid" : "格覽", lang);
    }
}

// ============================================================================
// Page ③: 十八區溫度 (Hong Kong 18 Districts Temperature Map)
// ============================================================================
void HkDashboardUi::RenderPage3DistrictMap(HkCanvas& c, const HkWeatherData& wx,
                                           const HkDeviceStatus& dev,
                                           bool rainfall_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const char* title =
        en ? (rainfall_mode ? "③ 18 Districts · Rain" : "③ 18 Districts · Temp")
           : (rainfall_mode ? "③ 十八區溫度 · 60分雨量" : "③ 十八區溫度 · 實時地圖");
    DrawHeader(c, title, dev, wx.rhrread_update_time, &wx);

    // --- Left: Hong Kong Coastline Map (x = 4..274, y = 27..279) ---
    constexpr int kMapX = 4;
    constexpr int kMapY = 27;
    constexpr int kMapW = 270;
    constexpr int kMapH = 252;
    c.RoundRect(kMapX, kMapY, kMapW, kMapH, 4, true);

    HkMapViewport vp;
    vp.x = kMapX + 8;
    vp.y = kMapY + 18;
    vp.width = kMapW - 16;
    vp.height = kMapH - 36;
    DrawHkCoastBase(c, vp, true);

    // Compute territory-wide min/max for map summary badge
    int min_v = 999;
    int max_v = -999;
    for (int i = 0; i < kHkDistrictCount; ++i) {
        const auto& dw = wx.districts[i];
        if (!rainfall_mode && dw.temp_valid) {
            min_v = std::min(min_v, dw.temp_c);
            max_v = std::max(max_v, dw.temp_c);
        } else if (rainfall_mode && dw.rain_valid && !dw.rain_maintenance) {
            min_v = std::min(min_v, dw.rain_max_mm);
            max_v = std::max(max_v, dw.rain_max_mm);
        }
    }

    // Curated non-overlapping map callouts across HK geography
    // (All 18 districts are also displayed in full in the right-hand sidebar!)
    struct MapLabelSlot {
        int district_idx;
        int label_x;
        int label_y;
    };
    static constexpr MapLabelSlot kMapSlots[] = {
        {static_cast<int>(HkDistrictId::kNorth), 108, 44},          // 北區 / Nth
        {static_cast<int>(HkDistrictId::kYuenLong), 40, 68},        // 元朗 / YL
        {static_cast<int>(HkDistrictId::kTaiPo), 178, 66},          // 大埔 / TP
        {static_cast<int>(HkDistrictId::kTuenMun), 9, 108},         // 屯門 / TM
        {static_cast<int>(HkDistrictId::kTsuenWan), 68, 104},       // 荃灣 / TW
        {static_cast<int>(HkDistrictId::kShaTin), 146, 108},        // 沙田 / ST
        {static_cast<int>(HkDistrictId::kSaiKung), 214, 128},       // 西貢 / SK
        {static_cast<int>(HkDistrictId::kKwaiTsing), 18, 146},      // 葵青 / KTs
        {static_cast<int>(HkDistrictId::kYauTsimMong), 120, 147},   // 油尖 / YTM
        {static_cast<int>(HkDistrictId::kKwunTong), 194, 168},      // 觀塘 / KT
        {static_cast<int>(HkDistrictId::kCentralWestern), 76, 194}, // 中西 / C&W
        {static_cast<int>(HkDistrictId::kEastern), 198, 206},       // 東區 / East
        {static_cast<int>(HkDistrictId::kSouthern), 130, 236},      // 南區 / Sth
        {static_cast<int>(HkDistrictId::kIslands), 10, 224},        // 離島 / Isl
    };

    const int home_d = std::clamp<int>(dev.home_district, 0, kHkDistrictCount - 1);

    auto format_pill = [&](int d_idx, char* out, size_t out_sz) {
        const char* sh = DistrictShortName(d_idx, lang);
        const char* sep = en ? " " : "";
        const HkDistrictWeather& dw = wx.districts[d_idx];
        if (!rainfall_mode) {
            if (dw.temp_valid) std::snprintf(out, out_sz, "%s%s%d°", sh, sep, dw.temp_c);
            else std::snprintf(out, out_sz, "%s%s--", sh, sep);
        } else {
            if (!dw.rain_valid) std::snprintf(out, out_sz, "%s%s--", sh, sep);
            else if (dw.rain_maintenance) std::snprintf(out, out_sz, "%s%s%s", sh, sep, en ? "M" : "修");
            else std::snprintf(out, out_sz, "%s%s%d", sh, sep, dw.rain_max_mm);
        }
    };

    // Cartographic North compass rose in top-right open water
    hk_icons::DrawCompassRose(c, kMapX + kMapW - 14, kMapY + 18);

    // First pass: draw all haloed leader lines & station pins beneath badges
    for (const auto& slot : kMapSlots) {
        const HkDistrictMeta& m = GetHkDistrictMeta(slot.district_idx);
        const HkDistrictWeather& dw = wx.districts[slot.district_idx];

        int px = 0, py = 0;
        ProjectHkPoint(vp, m.lon, m.lat, &px, &py);

        char val[20];
        format_pill(slot.district_idx, val, sizeof(val));
        const int tw = c.MeasureText(fonts_.f12, val);
        const int bw = tw + 6;
        const int bh = 15;
        const int bx = std::clamp(slot.label_x, kMapX + 3, kMapX + kMapW - bw - 3);
        const int by = std::clamp(slot.label_y, kMapY + 18, kMapY + kMapH - bh - 19);

        ConnectPinToBox(c, px, py, bx, by, bw, bh);

        if (slot.district_idx == home_d) {
            c.FillCircle(px, py, 4, false);
            c.Circle(px, py, 4, true);
            c.FillCircle(px, py, 2, true);
        } else if (rainfall_mode && dw.rain_valid && dw.rain_max_mm >= 30) {
            c.FillCircle(px, py, 4, false);
            c.FillCircle(px, py, 3, true);
        } else {
            c.FillCircle(px, py, 3, false);
            c.FillCircle(px, py, 2, true);
        }
    }

    // Second pass: crisp 3-tier monochrome pill badges on top of pins/lines
    for (const auto& slot : kMapSlots) {
        const HkDistrictWeather& dw = wx.districts[slot.district_idx];

        char val[20];
        format_pill(slot.district_idx, val, sizeof(val));

        const int tw = c.MeasureText(fonts_.f12, val);
        const bool is_home = (slot.district_idx == home_d);
        const int mm = (rainfall_mode && dw.rain_valid && !dw.rain_maintenance) ? dw.rain_max_mm : 0;
        const bool mid_rain = rainfall_mode && !is_home && (mm >= 10 && mm < 30);
        const bool heavy_rain = rainfall_mode && (mm >= 30);
        const bool extreme_rain = rainfall_mode && (mm >= 70);

        const int bw = tw + (mid_rain ? 9 : 6);
        const int bh = 15;
        const int bx = std::clamp(slot.label_x, kMapX + 3, kMapX + kMapW - bw - 3);
        const int by = std::clamp(slot.label_y, kMapY + 18, kMapY + kMapH - bh - 19);

        if (is_home || heavy_rain) {
            if (extreme_rain) {
                // Double-frame alert halo for >= 70mm Black Rainstorm hotspots
                c.FillRoundRect(bx - 2, by - 2, bw + 4, bh + 4, 4, false);
                c.RoundRect(bx - 2, by - 2, bw + 4, bh + 4, 4, true);
            }
            c.FillRoundRect(bx, by, bw, bh, 3, true);
            c.DrawText(fonts_.f12, bx + 3, by + 1, val, false);
        } else if (mid_rain) {
            // Tier 2 (10-29mm): Crisp white pill with bold 3px black left accent tab
            c.FillRoundRect(bx, by, bw, bh, 3, false);
            c.RoundRect(bx, by, bw, bh, 3, true);
            c.FillRect(bx + 1, by + 2, 3, bh - 4, true);
            c.DrawText(fonts_.f12, bx + 6, by + 1, val, true);
        } else {
            // Tier 1 (normal temp or <10mm rain): Clean rounded white pill
            c.FillRoundRect(bx, by, bw, bh, 3, false);
            c.RoundRect(bx, by, bw, bh, 3, true);
            c.DrawText(fonts_.f12, bx + 3, by + 1, val, true);
        }
    }

    // Top-left map title chip & bottom stats bar with geographically accurate 10km scale bar
    const char* map_chip =
        en ? (rainfall_mode ? "60m Rain (mm)" : "Live Temp (°C)")
           : (rainfall_mode ? "過去60分(mm)" : "實時氣溫(°C)");
    const int chip_w = std::max(86, c.MeasureText(fonts_.f12, map_chip) + 12);
    c.FillRoundRect(kMapX + 5, kMapY + 4, chip_w, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, kMapX + 5 + chip_w / 2, kMapY + 5, map_chip, false);

    // Accurate 10 km scale bar projected at 22.30N (10 km ~= 0.0972 deg lon)
    int sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;
    ProjectHkPoint(vp, 114.000f, 22.300f, &sx0, &sy0);
    ProjectHkPoint(vp, 114.0972f, 22.300f, &sx1, &sy1);
    const int km10_px = std::clamp(sx1 - sx0, 24, 52);

    c.FillRect(kMapX + 2, kMapY + kMapH - 17, kMapW - 4, 15, false);
    c.HLine(kMapX, kMapY + kMapH - 18, kMapW, true);
    char stat_buf[48];
    if (min_v <= max_v) {
        if (!rainfall_mode) {
            std::snprintf(stat_buf, sizeof(stat_buf),
                          en ? "HK %d–%d°C  ■Home" : "全港 %d–%d°C  ■本區", min_v, max_v);
            c.DrawText(fonts_.f12, kMapX + 6, kMapY + kMapH - 16, stat_buf, true);
            const int sb_x = kMapX + kMapW - km10_px - 36;
            hk_icons::DrawScaleBar(c, sb_x, kMapY + kMapH - 10, km10_px);
            c.DrawText(fonts_.f12, sb_x + km10_px + 3, kMapY + kMapH - 16, "10km", true);
        } else {
            // Crisp vector 3-tier legend swatches (no missing Unicode block chars)
            std::snprintf(stat_buf, sizeof(stat_buf),
                          en ? "Max %dmm" : "最高%dmm", max_v);
            const int sw_x = kMapX + 6 + c.DrawText(fonts_.f12, kMapX + 6, kMapY + kMapH - 16, stat_buf, true) + 10;
            const int sy = kMapY + kMapH - 13;
            // Tier 2 swatch (white box with left black tab): 10+
            c.RoundRect(sw_x, sy, 10, 9, 2, true);
            c.FillRect(sw_x + 1, sy + 1, 3, 7, true);
            c.DrawText(fonts_.f12, sw_x + 12, sy - 3, "10+", true);
            // Tier 3 swatch (solid black pill): 30+
            const int s2 = sw_x + 40;
            c.FillRoundRect(s2, sy, 10, 9, 2, true);
            c.DrawText(fonts_.f12, s2 + 12, sy - 3, "30+", true);
            // Tier 4 swatch (double-framed solid black pill): 70+
            const int s3 = s2 + 40;
            c.RoundRect(s3 - 1, sy - 1, 12, 11, 2, true);
            c.FillRect(s3 + 1, sy + 1, 8, 7, true);
            c.DrawText(fonts_.f12, s3 + 13, sy - 3, "70+", true);
        }
    } else {
        std::snprintf(stat_buf, sizeof(stat_buf),
                      en ? "18 HK Districts ■Home" : "香港十八區  ■本區");
        c.DrawText(fonts_.f12, kMapX + 6, kMapY + kMapH - 16, stat_buf, true);
    }

    // --- Right: Complete 18-District Live Table with Inline Micro-Bars (x = 278..396) ---
    constexpr int kTblX = 278;
    constexpr int kTblY = 27;
    constexpr int kTblW = 118;
    constexpr int kTblH = 252;
    c.RoundRect(kTblX, kTblY, kTblW, kTblH, 4, true);
    c.FillRect(kTblX + 1, kTblY + 1, kTblW - 2, 16, true);
    c.DrawTextCentered(fonts_.f12, kTblX + kTblW / 2, kTblY + 2,
                       en ? (rainfall_mode ? "18 Districts (mm)" : "18 Districts (°C)")
                          : (rainfall_mode ? "十八區雨量(mm)" : "十八區氣溫(°C)"),
                       false);

    constexpr int kRowH = 13;
    const int list_y0 = kTblY + 18;
    const int bar_max_rain = std::max(30, max_v);
    const int temp_span = std::max(1, max_v - min_v);
    for (int i = 0; i < kHkDistrictCount; ++i) {
        const int ry = list_y0 + i * kRowH;
        const HkDistrictWeather& dw = wx.districts[i];
        const bool is_home = (i == home_d);

        if (is_home) {
            c.FillRect(kTblX + 2, ry, kTblW - 4, kRowH, true);
        } else if (i == 4 || i == 9 || i == 17) {
            // Subtle divider between 港島 / 九龍 / 新界 / 離島
            c.DashedHLine(kTblX + 3, ry, kTblW - 6, 1, 2, true);
        }

        const char* dname = CompactDistrictName(i, lang);
        c.DrawTextTruncated(fonts_.f12, kTblX + 4, ry, en ? 65 : 44, dname, !is_home);

        char vbuf[16];
        if (!rainfall_mode) {
            if (dw.temp_valid) std::snprintf(vbuf, sizeof(vbuf), "%d°", dw.temp_c);
            else std::snprintf(vbuf, sizeof(vbuf), "--");
        } else {
            if (!dw.rain_valid) std::snprintf(vbuf, sizeof(vbuf), "--");
            else if (dw.rain_maintenance) std::snprintf(vbuf, sizeof(vbuf), en ? "Mnt" : "維修");
            else if (dw.rain_has_min && dw.rain_min_mm != dw.rain_max_mm) {
                std::snprintf(vbuf, sizeof(vbuf), "%d-%d", dw.rain_min_mm, dw.rain_max_mm);
            } else {
                std::snprintf(vbuf, sizeof(vbuf), "%d", dw.rain_max_mm);
            }
        }
        const int vw = c.MeasureText(fonts_.f12, vbuf);
        c.DrawTextRight(fonts_.f12, kTblX + kTblW - 4, ry, vbuf, !is_home);

        // Inline visual micro-bar in the center channel between district name & number
        const int ch_l = kTblX + (en ? 70 : 44);
        const int ch_r = kTblX + kTblW - 6 - vw - 3;
        const int ch_w = ch_r - ch_l;
        if (ch_w >= 12) {
            const bool ink = !is_home;
            if (!rainfall_mode && dw.temp_valid && max_v > min_v) {
                // Relative temperature slider bar (cool left -> warm right)
                c.HLine(ch_l, ry + 6, ch_w, ink);
                const int pos = ((dw.temp_c - min_v) * (ch_w - 4)) / temp_span;
                c.FillRect(ch_l + pos, ry + 4, 4, 5, ink);
            } else if (rainfall_mode && dw.rain_valid && !dw.rain_maintenance &&
                       dw.rain_max_mm > 0) {
                // Inline proportional rainfall bar
                c.Rect(ch_l, ry + 4, ch_w, 5, ink);
                const int fw = std::max(2, (dw.rain_max_mm * (ch_w - 2)) / bar_max_rain);
                c.FillRect(ch_l + 1, ry + 5, std::min(ch_w - 2, fw), 3, ink);
            }
        }
    }

    DrawBottomNav(c, HkPage::kDistrictMap,
                  en ? (rainfall_mode ? "Temp" : "Rain") : (rainfall_mode ? "氣溫" : "雨量"),
                  lang);
}

// ============================================================================
// Page ④: 大雨及雷暴區域資訊 (Heavy Rain & Thunderstorm Regional Info)
// ============================================================================
void HkDashboardUi::RenderPage4HeavyRainThunder(HkCanvas& c,
                                                const HkWeatherData& wx,
                                                const HkDeviceStatus& dev,
                                                bool detail_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const char* title =
        en ? (detail_mode ? "④ Rain & Storm · Info" : "④ Heavy Rain & Storm")
           : (detail_mode ? "④ 大雨及雷暴 · 警告詳情" : "④ 大雨及雷暴區域資訊");
    DrawHeader(c, title, dev, wx.rhrread_update_time, &wx);

    // --- Top Row: 4 Severe-Weather Status Chips (y = 27..49) ---
    struct Chip {
        const char* label;
        bool active;
    };
    const Chip chips[4] = {
        {RainstormChipLabel(wx.rainstorm_level, lang), wx.rainstorm_level > 0},
        {en ? (wx.thunderstorm_active ? "T-Storm" : "T-Storm:No")
            : (wx.thunderstorm_active ? "雷暴警告" : "雷暴:無"),
         wx.thunderstorm_active || wx.any_lightning},
        {en ? (wx.nt_flood_active ? "NT Flood" : "Flood:No")
            : (wx.nt_flood_active ? "北區水浸" : "水浸:無"),
         wx.nt_flood_active},
        {en ? (wx.local_heavy_rain_active ? "Heavy Rain" : "H-Rain:No")
            : (wx.local_heavy_rain_active ? "局部大雨" : "局部大雨:無"),
         wx.local_heavy_rain_active},
    };

    constexpr int kChipW = 94;
    constexpr int kChipGap = 4;
    for (int i = 0; i < 4; ++i) {
        const int cx = 6 + i * (kChipW + kChipGap);
        const bool active = chips[i].active;
        if (active) {
            c.FillRoundRect(cx, 27, kChipW, 21, 3, true);
        } else {
            c.RoundRect(cx, 27, kChipW, 21, 3, true);
        }
        const int lw = c.MeasureText(fonts_.f12, chips[i].label);
        const int group_w = 14 + lw;
        const int gx = cx + std::max(3, (kChipW - group_w) / 2);
        hk_icons::DrawMiniAlertIcon(c, gx, 32, i, !active);
        c.DrawText(fonts_.f12, gx + 14, 31, chips[i].label, !active);
    }

    if (!detail_mode) {
        // --- Mode 0: Regional Rain/Lightning Map + HKO Threshold Chart + Alerts ---
        constexpr int kMapX = 6;
        constexpr int kMapY = 52;
        constexpr int kMapW = 222;
        constexpr int kMapH = 182;
        c.RoundRect(kMapX, kMapY, kMapW, kMapH, 4, true);

        HkMapViewport vp;
        vp.x = kMapX + 6;
        vp.y = kMapY + 6;
        vp.width = kMapW - 12;
        vp.height = kMapH - 12;
        DrawHkCoastBase(c, vp, true);
        hk_icons::DrawCompassRose(c, kMapX + kMapW - 14, kMapY + 16);

        // Overlay geometrically non-overlapping regional rain & lightning markers
        struct StormMapZone {
            float lon;
            float lat;
            int bx;   // Curated badge x inside map box
            int by;   // Curated badge y inside map box
            int d0;
            int d1;   // Inclusive district range [d0..d1]
        };
        static constexpr StormMapZone kStormZones[] = {
            {114.150f, 22.515f, 114,  56, 13, 13},  // 北區
            {114.032f, 22.448f,  34,  78, 12, 12},  // 元朗
            {114.185f, 22.455f, 168,  72, 14, 14},  // 大埔
            {113.970f, 22.390f,  11, 114, 11, 11},  // 屯門
            {114.110f, 22.370f,  42, 144,  9, 10},  // 荃灣/葵青
            {114.205f, 22.390f, 102, 108, 15, 15},  // 沙田
            {114.300f, 22.382f, 194, 148, 16, 16},  // 西貢
            {114.185f, 22.322f, 156, 168,  4,  8},  // 九龍 (5區最高)
            {114.180f, 22.265f, 146, 208,  0,  3},  // 港島 (4區最高)
            {113.950f, 22.262f,  24, 208, 17, 17},  // 離島
        };

        struct ZoneComputed {
            int px;
            int py;
            int max_mm;
            bool has_lt;
            bool has_adv;
            bool any_valid;
            int lx;
            int ly;
            int bw;
            int bh;
            char mb[12];
        };
        std::array<ZoneComputed, 10> zc = {};

        for (size_t idx = 0; idx < 10; ++idx) {
            const auto& z = kStormZones[idx];
            auto& out = zc[idx];
            for (int d = z.d0; d <= z.d1; ++d) {
                const auto& dw = wx.districts[d];
                if (dw.rain_valid) {
                    out.any_valid = true;
                    out.max_mm = std::max(out.max_mm, dw.rain_max_mm);
                }
                if (dw.lightning_occur || dw.thunder_affected) out.has_lt = true;
                if (dw.heavy_rain_advisory || dw.flood_affected) out.has_adv = true;
            }
            ProjectHkPoint(vp, z.lon, z.lat, &out.px, &out.py);
            std::snprintf(out.mb, sizeof(out.mb), "%d", out.max_mm);
            const bool mid = (out.max_mm >= 10 && out.max_mm < 30);
            out.bw = c.MeasureText(fonts_.f12, out.mb) + (mid ? 9 : 6);
            out.bh = 14;
            out.lx = std::clamp(z.bx, kMapX + 3, kMapX + kMapW - out.bw - 3);
            out.ly = std::clamp(z.by, kMapY + 3, kMapY + kMapH - out.bh - 3);
        }

        // Pass 1: Haloed leader lines & station severity symbols
        for (const auto& out : zc) {
            if (out.any_valid && out.max_mm >= 1) {
                ConnectPinToBox(c, out.px, out.py, out.lx, out.ly, out.bw, out.bh);
            }
            if (out.max_mm >= 70 || out.has_adv) {
                c.FillCircle(out.px, out.py, 6, false);
                c.Circle(out.px, out.py, 6, true);
                c.FillCircle(out.px, out.py, 4, true);
            } else if (out.max_mm >= 30) {
                c.FillCircle(out.px, out.py, 5, false);
                c.FillCircle(out.px, out.py, 4, true);
            } else if (out.max_mm >= 10) {
                c.FillCircle(out.px, out.py, 4, false);
                c.Circle(out.px, out.py, 4, true);
                c.FillRect(out.px - 3, out.py, 7, 3, true);
            } else if (out.max_mm >= 1) {
                c.FillCircle(out.px, out.py, 3, false);
                c.Circle(out.px, out.py, 3, true);
            } else {
                c.FillCircle(out.px, out.py, 1, true);
            }
            if (out.has_lt) {
                c.FillCircle(out.px + 6, out.py - 5, 4, false);
                hk_icons::DrawLightningBolt(c, out.px + 6, out.py - 5, 8, true);
            }
        }

        // Pass 2: 3-tier monochrome rainfall value badges cleanly above all lines/dots
        for (const auto& out : zc) {
            if (!out.any_valid || out.max_mm < 1) continue;
            if (out.max_mm >= 70) {
                c.FillRoundRect(out.lx - 2, out.ly - 2, out.bw + 4, out.bh + 4, 4, false);
                c.RoundRect(out.lx - 2, out.ly - 2, out.bw + 4, out.bh + 4, 4, true);
                c.FillRoundRect(out.lx, out.ly, out.bw, out.bh, 2, true);
                c.DrawText(fonts_.f12, out.lx + 3, out.ly, out.mb, false);
            } else if (out.max_mm >= 30) {
                c.FillRoundRect(out.lx, out.ly, out.bw, out.bh, 2, true);
                c.DrawText(fonts_.f12, out.lx + 3, out.ly, out.mb, false);
            } else if (out.max_mm >= 10) {
                c.FillRoundRect(out.lx, out.ly, out.bw, out.bh, 2, false);
                c.RoundRect(out.lx, out.ly, out.bw, out.bh, 2, true);
                c.FillRect(out.lx + 1, out.ly + 2, 3, out.bh - 4, true);
                c.DrawText(fonts_.f12, out.lx + 6, out.ly, out.mb, true);
            } else {
                c.FillRoundRect(out.lx, out.ly, out.bw, out.bh, 2, false);
                c.RoundRect(out.lx, out.ly, out.bw, out.bh, 2, true);
                c.DrawText(fonts_.f12, out.lx + 3, out.ly, out.mb, true);
            }
        }

        // Map Legend Box (y = 238..279)
        c.RoundRect(kMapX, 238, kMapW, 41, 4, true);
        std::string w_line = en ? "60m Rain " : "過去60分雨量 ";
        w_line += wx.rainfall_window.empty() ? "--:--" : wx.rainfall_window;
        if (wx.peak_rain_district >= 0 && wx.peak_rain_mm > 0) {
            char pk[32];
            std::snprintf(pk, sizeof(pk), en ? " Max %dmm" : " 最高%dmm", wx.peak_rain_mm);
            w_line += pk;
        }
        c.DrawTextTruncated(fonts_.f12, kMapX + 6, 241, kMapW - 10, w_line.c_str(), true);

        // Visual key on line 2 (even breathing room across 222px legend box)
        int lx = kMapX + 10;
        const int ly = 264;
        c.Circle(lx, ly, 3, true);
        c.DrawText(fonts_.f12, lx + 5, 257, "1–9", true);
        lx += 38;
        c.Circle(lx, ly, 4, true);
        c.FillRect(lx - 3, ly, 7, 3, true);
        c.DrawText(fonts_.f12, lx + 6, 257, "10–29", true);
        lx += 52;
        c.FillCircle(lx, ly, 4, true);
        c.DrawText(fonts_.f12, lx + 6, 257, "30+", true);
        lx += 36;
        c.Circle(lx, ly, 5, true);
        c.FillCircle(lx, ly, 3, true);
        c.DrawText(fonts_.f12, lx + 7, 257, "70+", true);
        lx += 38;
        hk_icons::DrawLightningBolt(c, lx, ly, 9, true);
        c.DrawText(fonts_.f12, lx + 6, 257, en ? "Ltng" : "雷電", true);

        // --- Right Panel: HKO Threshold Bar Chart + Alerts (x = 232..394) ---
        constexpr int kRx = 232;
        constexpr int kRw = 162;

        // Top right box: Regional Rain & Lightning Ranking with 30/50/70mm Threshold Lines
        c.RoundRect(kRx, 52, kRw, 111, 4, true);
        c.FillRect(kRx + 1, 53, kRw - 2, 16, true);
        c.DrawText(fonts_.f12, kRx + 6, 54,
                   en ? "Top Rain & Lightning" : "各區雨量及雷電排行", false);

        // Rank districts by rainfall + severe flags
        std::array<int, kHkDistrictCount> order = {};
        for (int i = 0; i < kHkDistrictCount; ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            const auto& da = wx.districts[a];
            const auto& db = wx.districts[b];
            const int sa = (da.rain_valid ? da.rain_max_mm * 10 : 0) +
                           (da.heavy_rain_advisory ? 500 : 0) +
                           (da.lightning_occur ? 100 : 0) +
                           (da.thunder_affected ? 5 : 0);
            const int sb = (db.rain_valid ? db.rain_max_mm * 10 : 0) +
                           (db.heavy_rain_advisory ? 500 : 0) +
                           (db.lightning_occur ? 100 : 0) +
                           (db.thunder_affected ? 5 : 0);
            if (sa != sb) return sa > sb;
            return a < b;
        });

        const bool has_activity =
            (wx.peak_rain_mm > 0) || wx.any_lightning ||
            wx.local_heavy_rain_active || wx.thunderstorm_active;

        if (has_activity) {
            const int max_bar = std::max(70, ((wx.peak_rain_mm + 9) / 10) * 10);
            const int bar_x = kRx + (en ? 70 : 55);
            const int bar_w = en ? 49 : 64;
            const int chart_top = 72;
            const int chart_bot = 148;

            // Vertical dotted HKO Rainstorm threshold lines: 30mm (Amber), 50mm (Red), 70mm (Black)
            static constexpr int kThresholds[3] = {30, 50, 70};
            for (int ti = 0; ti < 3; ++ti) {
                if (kThresholds[ti] > max_bar) continue;
                const int tx = bar_x + (kThresholds[ti] * (bar_w - 2)) / max_bar;
                c.DashedVLine(tx, chart_top, chart_bot - chart_top, 1, 2, true);
                char tlbl[8];
                std::snprintf(tlbl, sizeof(tlbl), "%d", kThresholds[ti]);
                DrawMiniDigitsCentered(c, tx, chart_bot + 4, tlbl, true);
            }
            c.DrawText(fonts_.f12, kRx + 5, chart_bot, en ? "HKO Limit" : "暴雨門檻", true);
            c.DrawTextRight(fonts_.f12, kRx + kRw - 4, chart_bot, "mm", true);

            for (int r = 0; r < 5; ++r) {
                const int di = order[r];
                const HkDistrictWeather& dw = wx.districts[di];
                const int ry = 72 + r * 15;

                const char* rname = CompactDistrictName(di, lang);
                c.DrawTextTruncated(fonts_.f12, kRx + 4, ry, en ? 57 : 42, rname, true);
                if (dw.lightning_occur || dw.thunder_affected) {
                    hk_icons::DrawLightningBolt(c, bar_x - 5, ry + 6, 9, true);
                }

                c.FillRect(bar_x, ry + 3, bar_w, 8, false);
                c.Rect(bar_x, ry + 3, bar_w, 8, true);
                const int mm = dw.rain_valid ? dw.rain_max_mm : 0;
                const int fill = std::min(bar_w - 2, (mm * (bar_w - 2)) / max_bar);
                if (fill > 0) {
                    if (mm >= 30) {
                        c.FillRect(bar_x + 1, ry + 4, fill, 6, true);
                    } else {
                        c.FillDitherRect(bar_x + 1, ry + 4, fill, 6, HkDitherMode::kHatchDiag);
                        c.VLine(bar_x + fill, ry + 4, 6, true);
                    }
                }

                char mmbuf[14];
                if (!dw.rain_valid) std::snprintf(mmbuf, sizeof(mmbuf), "--");
                else std::snprintf(mmbuf, sizeof(mmbuf), "%dmm", mm);
                c.DrawTextRight(fonts_.f12, kRx + kRw - 4, ry, mmbuf, true);
            }
        } else {
            // Calm/dry map overlay: subtle regional markers + crisp All-Clear badge
            struct CalmTag {
                const char* tc;
                const char* en_lbl;
                int x;
                int y;
            };
            static constexpr CalmTag kCalmTags[] = {
                {"新界北", "NT Nth",   112,  58},
                {"新界西", "NT West",   24,  84},
                {"沙田",   "Sha Tin",  136, 102},
                {"西貢",   "Sai Kung", 174, 146},
                {"九龍",   "Kowloon",  142, 166},
                {"港島",   "HK Isl.",  144, 206},
                {"離島",   "Islands",   18, 206},
            };
            for (const auto& t : kCalmTags) {
                const char* lbl = en ? t.en_lbl : t.tc;
                const int tw = c.MeasureText(fonts_.f12, lbl);
                const int tx = std::clamp(t.x, kMapX + 3, kMapX + kMapW - tw - 9);
                c.FillRoundRect(tx, t.y, tw + 6, 14, 2, false);
                c.RoundRect(tx, t.y, tw + 6, 14, 2, true);
                c.DrawText(fonts_.f12, tx + 3, t.y, lbl, true);
            }
            const char* dry_lbl = en ? "No Rain" : "全港無雨";
            const int dry_w = c.MeasureText(fonts_.f12, dry_lbl) + 26;
            c.FillRoundRect(kMapX + 6, kMapY + 5, dry_w, 16, 3, true);
            hk_icons::DrawShieldCheck(c, kMapX + 10, kMapY + 7, false);
            c.DrawText(fonts_.f12, kMapX + 24, kMapY + 6, dry_lbl, false);

            // Calm/dry right panel: shield-check + 4-region zero-rain gauges
            hk_icons::DrawShieldCheck(c, kRx + 6, 75, true);
            c.DrawText(fonts_.f12, kRx + 21, 74,
                       en ? "0 mm in past 60 min" : "過去60分鐘錄得 0 mm", true);
            c.DrawText(fonts_.f12, kRx + 21, 89,
                       en ? "No lightning detected" : "全港無區域閃電活動", true);
            c.DashedHLine(kRx + 6, 105, kRw - 12, 2, 2, true);
            static constexpr const char* kZonesTc[4] = {
                "港島四區", "九龍五區", "新界八區", "離島區域"};
            static constexpr const char* kZonesEn[4] = {
                "HK Island", "Kowloon", "New Terr.", "Islands"};
            for (int z = 0; z < 4; ++z) {
                const int zy = 109 + z * 13;
                c.DrawText(fonts_.f12, kRx + 6, zy, en ? kZonesEn[z] : kZonesTc[z], true);
                c.RoundRect(kRx + 64, zy + 4, 46, 5, 2, true);
                c.DrawTextRight(fonts_.f12, kRx + kRw - 6, zy, "0 mm", true);
            }
        }

        // Bottom right box: Active Warnings / Localized Heavy Rain Tips (y = 167..279)
        c.RoundRect(kRx, 167, kRw, 112, 4, true);
        c.FillRect(kRx + 1, 168, kRw - 2, 17, true);
        c.DrawText(fonts_.f12, kRx + 6, 169,
                   en ? "Rain & Storm Advisories" : "大雨及雷暴提示", false);

        std::string tip_text;
        for (const auto& tip : wx.special_tips) {
            if (tip.is_heavy_rain_related) {
                if (!tip_text.empty()) tip_text += "\n";
                tip_text += tip.desc;
            }
        }
        for (const auto& w : wx.warnings) {
            if (w.key == "WRAIN" || w.key == "WTS" || w.key == "WFNTSA" || w.key == "WL") {
                if (!tip_text.empty()) tip_text += "\n";
                if (!w.contents.empty()) {
                    tip_text += (w.contents.size() > 1 ? w.contents[1] : w.contents[0]);
                } else {
                    tip_text += w.name + (en ? " is in force." : "現正生效。");
                }
            }
        }
        if (tip_text.empty() && !wx.special_tips.empty()) {
            tip_text = wx.special_tips[0].desc;
        }
        if (tip_text.empty()) {
            tip_text = en ? "No rainstorm, thunderstorm, flooding, or localized heavy rain advisories in force."
                          : "現時沒有暴雨、雷暴、水浸或局部地區大雨提示生效，全港天氣平穩。";
        }
        c.DrawTextWrapped(fonts_.f12, kRx + 6, 189, kRw - 12, 6, 1,
                          tip_text.c_str(), true);

        DrawBottomNav(c, HkPage::kHeavyRainThunder, en ? "Info" : "詳情", lang);
    } else {
        // --- Mode 1: Full Warning Bulletins & Readable 18-District Rain Table ---
        c.RoundRect(6, 52, 388, 120, 4, true);
        c.FillRect(7, 53, 386, 17, true);
        c.DrawText(fonts_.f12, 12, 54,
                   en ? "HKO Warning Bulletins & Special Weather Tips"
                      : "天文台警告及特別天氣提示詳情",
                   false);

        std::string body;
        for (const auto& tip : wx.special_tips) {
            if (!body.empty()) body += "\n";
            body += (en ? "[Special Tip] " : "【特別提示】") + tip.desc;
        }
        for (const auto& w : wx.warnings) {
            if (!body.empty()) body += "\n";
            const std::string lbl = hk_weather::WarningShortLabel(w.key, w.code, w.name, lang);
            body += (en ? "[" : "【") + lbl + (en ? "] " : "】");
            if (w.contents.size() > 1) body += w.contents[1];
            else if (!w.contents.empty()) body += w.contents[0];
            else body += w.name + (en ? " is in force." : "現正生效。");
        }
        if (body.empty()) {
            body = en ? "No rainstorm warning, thunderstorm warning, NT flooding announcement, or localized heavy rain advisory in force."
                      : "現時香港天文台沒有發出暴雨警告、雷暴警告、新界北部水浸特別報告或局部地區大雨提示。";
        }
        c.DrawTextWrapped(fonts_.f14, 12, 74, 376, 5, 2, body.c_str(), true);

        // Bottom 18-District Rainfall Grid (3 cols x 6 rows, crisp left-bar severity encoding)
        c.RoundRect(6, 176, 388, 103, 4, true);
        c.FillRect(7, 177, 386, 16, true);
        std::string rf_hdr = en ? "18-Dist 60m Rain (mm)" : "十八區過去60分鐘雨量";
        if (!wx.rainfall_window.empty()) rf_hdr += " " + wx.rainfall_window;
        c.DrawText(fonts_.f12, 12, 178, rf_hdr.c_str(), false);
        // Crisp vector legend swatches on inverted header bar (white ink on black)
        c.FillRect(272, 180, 3, 10, false);
        c.DrawText(fonts_.f12, 277, 178, "≥30mm", false);
        c.FillRoundRect(326, 180, 10, 10, 2, false);
        c.DrawText(fonts_.f12, 338, 178, "≥70mm", false);

        // Clean vertical column dividers
        c.VLine(135, 194, 84, true);
        c.VLine(265, 194, 84, true);

        constexpr int kColW = 128;
        for (int i = 0; i < kHkDistrictCount; ++i) {
            const int col = i / 6;
            const int row = i % 6;
            const int rx = 9 + col * 130;
            const int ry = 195 + row * 14;
            const HkDistrictWeather& dw = wx.districts[i];
            const int mm = (dw.rain_valid && !dw.rain_maintenance) ? dw.rain_max_mm : 0;
            const bool extreme = (mm >= 70);
            const bool heavy = (mm >= 30 && mm < 70);
            const bool moderate = (mm >= 10 && mm < 30);

            if (row > 0) {
                c.DashedHLine(rx, ry, kColW - 4, 1, 3, true);
            }
            if (extreme) {
                // Only extreme >=70mm Black Rainstorm hotspots invert full row for immediate focus
                c.FillRoundRect(rx, ry + 1, kColW - 4, 13, 2, true);
            } else if (heavy) {
                // Bold 3px black left severity indicator for >=30mm
                c.FillRect(rx, ry + 2, 3, 11, true);
            } else if (moderate) {
                // Crisp hollow 3px left indicator for 10-29mm
                c.Rect(rx, ry + 2, 3, 11, true);
            }

            std::string rv;
            if (en) {
                if (!dw.rain_valid) rv = "--";
                else if (dw.rain_maintenance) rv = "Mnt";
                else if (dw.rain_has_min && dw.rain_min_mm != dw.rain_max_mm) {
                    char rb[16];
                    std::snprintf(rb, sizeof(rb), "%d-%d", dw.rain_min_mm, dw.rain_max_mm);
                    rv = rb;
                } else {
                    char rb[16];
                    std::snprintf(rb, sizeof(rb), "%d", dw.rain_max_mm);
                    rv = rb;
                }
            } else {
                rv = FormatRainRange(dw, lang);
            }
            const int rvw = c.MeasureText(fonts_.f12, rv.c_str());
            const int max_name_w = kColW - 14 - rvw - (dw.lightning_occur ? 12 : 2);
            c.DrawTextTruncated(fonts_.f12, rx + 5, ry + 1, std::max(36, max_name_w),
                                CompactDistrictName(i, lang), !extreme);
            c.DrawTextRight(fonts_.f12, rx + kColW - 6, ry + 1, rv.c_str(), !extreme);
            if (dw.lightning_occur) {
                hk_icons::DrawLightningBolt(c, rx + kColW - 10 - rvw, ry + 7, 8, !extreme);
            }
        }

        DrawBottomNav(c, HkPage::kHeavyRainThunder, en ? "Map" : "地圖", lang);
    }
}

// ============================================================================
// Page ⑤: 日出日落 (One-Day Sunrise, Solar Noon & Sunset Dashboard)
// ============================================================================
void HkDashboardUi::RenderPage5SunTimes(HkCanvas& c, const HkWeatherData& wx,
                                        const HkDeviceStatus& dev,
                                        bool tomorrow_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);

    // Resolve target day (Today or Tomorrow), falling back to offline RTC NOAA calc
    HkSunDay day = tomorrow_mode ? wx.sun_tomorrow : wx.sun_today;
    HkSunDay next_day = wx.sun_tomorrow;
    if (!day.valid && dev.year >= 2000 && dev.month >= 1 && dev.day >= 1) {
        int ty = dev.year, tm = dev.month, td = dev.day;
        if (tomorrow_mode) {
            hk_weather::OffsetCalendarDate(dev.year, dev.month, dev.day, 1, &ty, &tm, &td);
        }
        hk_weather::ComputeHkSunDay(ty, tm, td, &day);
        int ny = 0, nm = 0, nd = 0;
        hk_weather::OffsetCalendarDate(dev.year, dev.month, dev.day, 1, &ny, &nm, &nd);
        hk_weather::ComputeHkSunDay(ny, nm, nd, &next_day);
    }
    if (!next_day.valid && day.valid && day.year >= 2000) {
        int ny = 0, nm = 0, nd = 0;
        hk_weather::OffsetCalendarDate(day.year, day.month, day.day, 1, &ny, &nm, &nd);
        hk_weather::ComputeHkSunDay(ny, nm, nd, &next_day);
    }

    std::string title;
    if (en) {
        title = tomorrow_mode ? "⑤ Sun · Tomorrow" : "⑤ Sunrise & Sunset";
        if (day.valid && !day.date_short.empty()) {
            title += " ";
            title += day.date_short;
        }
    } else {
        title = tomorrow_mode ? "⑤ 日出日落 · 明日" : "⑤ 日出日落";
        if (day.valid && !day.date_short.empty()) {
            title += " ";
            title += day.date_short;
        }
    }
    DrawHeader(c, title.c_str(), dev, wx.rhrread_update_time, &wx);

    if (!day.valid) {
        c.RoundRect(24, 92, 352, 108, 6, true);
        c.DrawTextCentered(fonts_.f16, 200, 122,
                           en ? "Waiting for Date & HKO Sun Data" : "等待日期及天文台日出日落資料",
                           true);
        c.DrawTextCentered(fonts_.f12, 200, 152,
                           en ? "Connect Wi-Fi or sync RTC to display daily sun path"
                              : "連線 Wi-Fi 或同步時間後即顯示當日日出日落曲線",
                           true);
        DrawBottomNav(c, HkPage::kSunTimes, en ? "+1d" : "明日", lang);
        return;
    }

    const int now_min =
        (dev.time_valid && !dev.clock_hhmm.empty() && dev.clock_hhmm != "--:--")
            ? hk_weather::ParseHHMMMinutes(dev.clock_hhmm)
            : hk_weather::ParseHHMMMinutes(wx.rhrread_update_time);
    const bool show_live_now = (!tomorrow_mode && now_min >= 0);
    const bool is_daytime =
        show_live_now && (now_min >= day.sunrise_min && now_min <= day.sunset_min);

    auto format_dur = [&](int mins) -> std::string {
        const int clamped = std::max(0, mins);
        const int h = clamped / 60;
        const int m = clamped % 60;
        char buf[32];
        if (en) {
            std::snprintf(buf, sizeof(buf), "%dh %02dm", h, m);
        } else {
            std::snprintf(buf, sizeof(buf), "%d小時%02d分", h, m);
        }
        return buf;
    };

    // --- 1. Hero 24-Hour Solar Path Card (y = 28..166, h = 138) ---
    c.RoundRect(6, 28, 388, 138, 5, true);

    // Top phase status pill + live countdown + source badge
    std::string pill_txt;
    std::string status_txt;
    bool pill_solid = false;

    if (tomorrow_mode) {
        pill_txt = en ? "TOMORROW" : "明日預覽";
        const int delta_min = wx.sun_today.valid
                                  ? (day.daylight_min - wx.sun_today.daylight_min)
                                  : day.daylight_delta_min;
        char buf[48];
        if (delta_min == 0) {
            status_txt = en ? "Same daylight as today" : "白晝時長與今日相若";
        } else if (en) {
            std::snprintf(buf, sizeof(buf), "Daylight %+d min vs today", delta_min);
            status_txt = buf;
        } else {
            std::snprintf(buf, sizeof(buf), "白晝較今日 %+d 分鐘", delta_min);
            status_txt = buf;
        }
    } else if (is_daytime) {
        pill_solid = true;
        pill_txt = en ? "DAYLIGHT" : "白晝中";
        const int rem = day.sunset_min - now_min;
        const int pct = day.daylight_min > 0
                            ? std::clamp(((now_min - day.sunrise_min) * 100) / day.daylight_min,
                                         0, 100)
                            : 50;
        char buf[64];
        if (en) {
            std::snprintf(buf, sizeof(buf), "Sunset in %s (%d%%)",
                          format_dur(rem).c_str(), pct);
        } else {
            std::snprintf(buf, sizeof(buf), "距日落 %s (%d%%)",
                          format_dur(rem).c_str(), pct);
        }
        status_txt = buf;
    } else if (show_live_now && now_min < day.sunrise_min) {
        pill_txt = en ? "PRE-DAWN" : "日出前";
        const int rem = day.sunrise_min - now_min;
        status_txt = (en ? "Sunrise in " : "距日出 ") + format_dur(rem);
    } else if (show_live_now) {
        pill_txt = en ? "NIGHT" : "已日落";
        if (next_day.valid && !next_day.sunrise_hhmm.empty()) {
            status_txt = (en ? "Next sunrise " : "明日日出 ") + next_day.sunrise_hhmm;
        } else {
            status_txt = en ? "Below horizon" : "太陽已落於地平線下";
        }
    } else {
        pill_txt = en ? "DAILY SUN" : "全日太陽";
        status_txt = (en ? "Daylight " : "全日日照 ") + format_dur(day.daylight_min);
    }

    const int pw = c.MeasureText(fonts_.f12, pill_txt.c_str()) + 10;
    if (pill_solid) {
        c.FillRoundRect(12, 32, pw, 15, 3, true);
        c.DrawText(fonts_.f12, 17, 33, pill_txt.c_str(), false);
    } else {
        c.RoundRect(12, 32, pw, 15, 3, true);
        c.DrawText(fonts_.f12, 17, 33, pill_txt.c_str(), true);
    }

    const char* src_txt = day.from_hko_api
                              ? (en ? "HKO SRS" : "香港天文台")
                              : (en ? "HK Astron." : "香港天文推算");
    const int src_w = c.MeasureText(fonts_.f12, src_txt);
    c.DrawTextRight(fonts_.f12, 388, 33, src_txt, true);

    const int status_x = 12 + pw + 6;
    const int status_max_w = std::max(60, 384 - src_w - status_x);
    c.DrawTextTruncated(fonts_.f12, status_x, 33, status_max_w, status_txt.c_str(), true);

    // Solar 24-hour trajectory plot geometry
    constexpr int kPlotX = 18;
    constexpr int kPlotW = 364;
    constexpr int kPlotTop = 53;
    constexpr int kHorizonY = 116;
    constexpr int kPlotBot = 148;
    constexpr int kDayAmp = 44;    // Peak height above horizon (apex y = 72)
    constexpr int kNightAmp = 24;  // Trough depth below horizon (trough y = 140)
    constexpr double kHalfPi = 1.5707963267948966;

    auto min_to_x = [&](int m) -> int {
        return kPlotX + (std::clamp(m, 0, 1440) * kPlotW + 720) / 1440;
    };

    const int rise_m = std::clamp(day.sunrise_min, 180, 660);
    const int set_m = std::clamp(day.sunset_min, rise_m + 60, 1320);
    const int noon_m = std::clamp(day.transit_min, rise_m + 30, set_m - 30);
    const int half_am = std::max(1, noon_m - rise_m);
    const int half_pm = std::max(1, set_m - noon_m);
    const int night_m = std::max(1, 1440 - (set_m - rise_m));

    auto sun_y_at_min = [&](double t_min) -> int {
        if (t_min >= static_cast<double>(rise_m) && t_min <= static_cast<double>(set_m)) {
            const double u = (t_min <= static_cast<double>(noon_m))
                                 ? (static_cast<double>(noon_m) - t_min) / static_cast<double>(half_am)
                                 : (t_min - static_cast<double>(noon_m)) / static_cast<double>(half_pm);
            const double elev = std::cos(std::clamp(u, 0.0, 1.0) * kHalfPi);
            return kHorizonY - static_cast<int>(std::lround(elev * static_cast<double>(kDayAmp)));
        }
        // Continuous night arch dipping smoothly to solar midnight below horizon
        double dist_from_edge = 0.0;
        if (t_min < static_cast<double>(rise_m)) {
            dist_from_edge = static_cast<double>(rise_m) - t_min;
        } else {
            dist_from_edge = t_min - static_cast<double>(set_m);
        }
        const double half_night = 0.5 * static_cast<double>(night_m);
        const double u = std::clamp(dist_from_edge / std::max(1.0, half_night), 0.0, 1.0);
        const double dip = std::sin(u * kHalfPi);
        return kHorizonY + static_cast<int>(std::lround(dip * static_cast<double>(kNightAmp)));
    };

    // Subtle below-horizon night zone shading
    c.FillDitherRect(kPlotX, kHorizonY + 1, kPlotW, kPlotBot - kHorizonY, HkDitherMode::kSparse12);

    // Subtle vertical time guide gridlines at 06:00, 12:00, 18:00
    for (int h = 6; h <= 18; h += 6) {
        const int gx = min_to_x(h * 60);
        c.DashedVLine(gx, kPlotTop + 4, kPlotBot - kPlotTop - 4, 2, 3, true);
    }

    const int x_dawn = min_to_x(day.dawn_min);
    const int x_rise = min_to_x(rise_m);
    const int x_noon = min_to_x(noon_m);
    const int x_set = min_to_x(set_m);
    const int x_dusk = min_to_x(day.dusk_min);

    // Compute exact curve y for every horizontal pixel column [0..kPlotW] on heap
    std::vector<int> curve_y(kPlotW + 1, kHorizonY);
    for (int dx = 0; dx <= kPlotW; ++dx) {
        const double t_min = (static_cast<double>(dx) * 1440.0) / static_cast<double>(kPlotW);
        curve_y[dx] = sun_y_at_min(t_min);
    }

    // Airy diagonal-hatched shading under daylight dome:
    // Today mode: hatches elapsed daylight (sunrise -> now, or full dome after sunset)
    // Tomorrow mode: hatches full daylight dome
    int shade_end_x = x_set;
    if (show_live_now) {
        if (now_min < rise_m) {
            shade_end_x = x_rise;
        } else if (now_min < set_m) {
            shade_end_x = min_to_x(now_min);
        } else {
            shade_end_x = x_set;
        }
    }
    for (int px = x_rise; px <= shade_end_x; ++px) {
        const int cy = curve_y[px - kPlotX];
        if (cy < kHorizonY) {
            for (int py = cy + 1; py < kHorizonY; ++py) {
                if (((px + py) % 6) == 0) {
                    c.Pixel(px, py, true);
                }
            }
        }
    }

    // Crisp horizon line + tiny civil twilight ticks at dawn & dusk
    c.HLine(kPlotX, kHorizonY, kPlotW + 1, true);
    if (x_dawn > kPlotX && x_dawn < x_rise) {
        c.VLine(x_dawn, kHorizonY - 2, 5, true);
    }
    if (x_dusk > x_set && x_dusk < kPlotX + kPlotW) {
        c.VLine(x_dusk, kHorizonY - 2, 5, true);
    }

    // Draw 24-hour sun trajectory curve:
    // Bold 2px solid arc above horizon, crisp dashed 1px curve below horizon
    for (int dx = 0; dx < kPlotW; ++dx) {
        const int x0 = kPlotX + dx;
        const int x1 = x0 + 1;
        const int y0 = curve_y[dx];
        const int y1 = curve_y[dx + 1];
        if (y0 <= kHorizonY && y1 <= kHorizonY) {
            c.Line(x0, y0, x1, y1, true);
            c.Line(x0, y0 + 1, x1, y1 + 1, true);
        } else if ((dx % 4) < 2) {
            c.Line(x0, y0, x1, y1, true);
        }
    }

    // Solar Noon apex marker + peak elevation callout cleanly above curve
    const int y_apex = curve_y[x_noon - kPlotX];
    c.FillCircle(x_noon, y_apex, 3, false);
    c.FillCircle(x_noon, y_apex, 2, true);
    char noon_lbl[32];
    if (en) {
        std::snprintf(noon_lbl, sizeof(noon_lbl), "Noon %s · %d°",
                      day.transit_hhmm.c_str(),
                      static_cast<int>(std::lround(day.max_altitude_deg)));
    } else {
        std::snprintf(noon_lbl, sizeof(noon_lbl), "中天 %s · %d°",
                      day.transit_hhmm.c_str(),
                      static_cast<int>(std::lround(day.max_altitude_deg)));
    }
    const int nw = c.MeasureText(fonts_.f12, noon_lbl);
    const int nx = std::clamp(x_noon - nw / 2, kPlotX + 2, kPlotX + kPlotW - nw - 2);
    c.FillRect(nx - 2, y_apex - 17, nw + 4, 13, false);
    c.DrawText(fonts_.f12, nx, y_apex - 17, noon_lbl, true);

    // Sunrise & Sunset horizon crossing markers + compact sky callouts
    c.FillCircle(x_rise, kHorizonY, 4, false);
    c.FillCircle(x_rise, kHorizonY, 3, true);
    c.FillCircle(x_set, kHorizonY, 4, false);
    c.FillCircle(x_set, kHorizonY, 3, true);

    const std::string rise_tag = "↑" + day.sunrise_hhmm;
    const int rtw = c.MeasureText(fonts_.f12, rise_tag.c_str());
    const int rtx = std::max(kPlotX + 2, x_rise - rtw - 6);
    c.FillRect(rtx - 2, kHorizonY - 16, rtw + 4, 13, false);
    c.DrawText(fonts_.f12, rtx, kHorizonY - 16, rise_tag.c_str(), true);

    const std::string set_tag = "↓" + day.sunset_hhmm;
    const int stw = c.MeasureText(fonts_.f12, set_tag.c_str());
    const int stx = std::min(kPlotX + kPlotW - stw - 2, x_set + 6);
    c.FillRect(stx - 2, kHorizonY - 16, stw + 4, 13, false);
    c.DrawText(fonts_.f12, stx, kHorizonY - 16, set_tag.c_str(), true);

    // Live current-time solar/lunar marker + drop hairline to horizon
    if (show_live_now) {
        const int x_now = min_to_x(now_min);
        const int y_now = curve_y[x_now - kPlotX];
        if (y_now < kHorizonY) {
            c.DashedVLine(x_now, y_now + 6, kHorizonY - y_now - 6, 2, 2, true);
        } else if (y_now > kHorizonY) {
            c.DashedVLine(x_now, kHorizonY + 1, y_now - kHorizonY - 5, 2, 2, true);
        }
        hk_icons::DrawSolarMarker(c, x_now, y_now, is_daytime);
        // Tiny pointer tick on horizon showing live time along 24h bar
        c.FillRect(x_now - 1, kHorizonY - 1, 3, 3, true);
    }

    // 24-hour axis ticks & time labels (00:00 .. 24:00)
    static constexpr const char* kAxisLabels[5] = {"00:00", "06:00", "12:00", "18:00", "24:00"};
    for (int i = 0; i < 5; ++i) {
        const int ax = kPlotX + (i * kPlotW) / 4;
        c.VLine(ax, kPlotBot - 2, 3, true);
        if (i == 0) {
            c.DrawText(fonts_.f12, ax, kPlotBot + 2, kAxisLabels[i], true);
        } else if (i == 4) {
            c.DrawTextRight(fonts_.f12, ax, kPlotBot + 2, kAxisLabels[i], true);
        } else {
            c.DrawTextCentered(fonts_.f12, ax, kPlotBot + 2, kAxisLabels[i], true);
        }
    }

    // --- 2. Two Side-by-Side Hero Cards: SUNRISE & SUNSET (y = 171..239, h = 68) ---
    // Left Card: SUNRISE
    c.RoundRect(6, 171, 191, 68, 5, true);
    hk_icons::DrawSunHorizonIcon(c, 13, 174, true, true);
    c.DrawText(fonts_.f16, 40, 175, en ? "Sunrise" : "日出", true);
    const std::string dawn_str = (en ? "Dawn " : "晨光 ") + day.dawn_hhmm;
    c.DrawTextRight(fonts_.f12, 190, 178, dawn_str.c_str(), true);
    c.DashedHLine(14, 195, 175, 2, 2, true);
    c.DrawTextCentered(fonts_.num42, 101, 192, day.sunrise_hhmm.c_str(), true);

    // Right Card: SUNSET
    c.RoundRect(203, 171, 191, 68, 5, true);
    hk_icons::DrawSunHorizonIcon(c, 210, 174, false, true);
    c.DrawText(fonts_.f16, 237, 175, en ? "Sunset" : "日落", true);
    const std::string dusk_str = (en ? "Dusk " : "昏影 ") + day.dusk_hhmm;
    c.DrawTextRight(fonts_.f12, 387, 178, dusk_str.c_str(), true);
    c.DashedHLine(211, 195, 175, 2, 2, true);
    c.DrawTextCentered(fonts_.num42, 298, 192, day.sunset_hhmm.c_str(), true);

    // --- 3. Bottom 3-Column Telemetry Bar (y = 244..277, h = 33) ---
    c.RoundRect(6, 244, 388, 33, 4, true);
    c.VLine(135, 248, 25, true);
    c.VLine(265, 248, 25, true);

    // Col 1: Daylight Duration
    c.DrawTextCentered(fonts_.f12, 70, 246, en ? "Daylight" : "白晝時長", true);
    c.DrawTextCentered(fonts_.f14, 70, 259, format_dur(day.daylight_min).c_str(), true);

    // Col 2: Solar Noon & Max Altitude
    c.DrawTextCentered(fonts_.f12, 200, 246, en ? "Solar Noon" : "正午中天", true);
    char transit_val[32];
    std::snprintf(transit_val, sizeof(transit_val), "%s · %d°",
                  day.transit_hhmm.c_str(),
                  static_cast<int>(std::lround(day.max_altitude_deg)));
    c.DrawTextCentered(fonts_.f14, 200, 259, transit_val, true);

    // Col 3: Night Duration
    const int night_dur = std::max(0, 1440 - day.daylight_min);
    c.DrawTextCentered(fonts_.f12, 330, 246, en ? "Night" : "黑夜時長", true);
    c.DrawTextCentered(fonts_.f14, 330, 259, format_dur(night_dur).c_str(), true);

    DrawBottomNav(c, HkPage::kSunTimes,
                  en ? (tomorrow_mode ? "Today" : "+1d")
                     : (tomorrow_mode ? "今日" : "明日"),
                  lang);
}

// ============================================================================
// Utility Screens: Splash, Settings, District Picker, Wi-Fi Portal, Shutdown
// ============================================================================
void HkDashboardUi::RenderSplash(HkCanvas& c, const char* status_line,
                                 const char* sub_line, HkLanguage lang) const {
    const bool en = (lang == HkLanguage::kEn);
    c.Clear(true);
    c.Rect(8, 8, 384, 284, true);
    c.Rect(11, 11, 378, 278, true);

    hk_icons::DrawWeatherIcon(c, 170, 34, 60, 52);
    c.DrawTextCentered(fonts_.f16, 200, 108,
                       en ? "Hong Kong Weather Dashboard" : "香港天氣儀表板", true);
    c.DrawTextCentered(fonts_.f14, 200, 132, "ZECTRIX NOTE 4 · ESP32-S3", true);
    c.HLine(72, 158, 256, true);
    c.DrawTextCentered(
        fonts_.f12, 200, 168,
        en ? "①Local → ②9-Day → ③18-Dist → ④Storm → ⑤Sun"
           : "①本區 → ②九天 → ③十八區溫度 → ④大雨雷暴 → ⑤日出日落",
        true);

    if (status_line && status_line[0] != '\0') {
        c.FillRoundRect(46, 202, 308, 28, 4, true);
        c.DrawTextCentered(fonts_.f14, 200, 208, status_line, false);
    }
    if (sub_line && sub_line[0] != '\0') {
        c.DrawTextCentered(fonts_.f12, 200, 240, sub_line, true);
    }
    c.DrawTextCentered(
        fonts_.f12, 200, 266,
        en ? "Data: Hong Kong Observatory Open Data (data.weather.gov.hk)"
           : "資料來源：香港天文台開放數據 (data.weather.gov.hk)",
        true);
}

void HkDashboardUi::RenderSettingsMenu(HkCanvas& c, const HkDeviceStatus& dev,
                                       int selected_index) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    c.Clear(true);
    DrawHeader(c, en ? "Settings · ZECTRIX NOTE 4" : "設定選單 · ZECTRIX NOTE 4", dev, "");

    char val_ref[32], val_cyc[32];
    std::snprintf(val_ref, sizeof(val_ref), en ? "%u min" : "%u 分鐘",
                  static_cast<unsigned>(dev.refresh_interval_min));
    if (dev.auto_cycle_sec > 0) {
        if (dev.auto_cycle_sec >= 120 && (dev.auto_cycle_sec % 60) == 0) {
            std::snprintf(val_cyc, sizeof(val_cyc), en ? "Every %um" : "每 %u 分鐘",
                          static_cast<unsigned>(dev.auto_cycle_sec / 60));
        } else {
            std::snprintf(val_cyc, sizeof(val_cyc), en ? "Every %us" : "每 %u 秒",
                          static_cast<unsigned>(dev.auto_cycle_sec));
        }
    } else {
        std::snprintf(val_cyc, sizeof(val_cyc), en ? "Off" : "關閉");
    }

    static constexpr const char* kTitlesTc[7] = {
        "選擇本區分區（香港十八區）",
        "顯示語言 / Language",
        "自動更新間隔（警報自動5分）",
        "無人操作自動輪播五頁",
        "天文台警報自動跳轉頁面",
        "立即同步香港天文台資料",
        "啟動 Wi-Fi QR 配網熱點",
    };
    static constexpr const char* kTitlesEn[7] = {
        "Home District (18 HK Districts)",
        "Language / 顯示語言",
        "Auto-Refresh (5m on Alert)",
        "Idle Auto-Switch 5 Pages",
        "HKO Alert Auto-Jump Page",
        "Sync HKO Weather Now",
        "Launch Wi-Fi QR Setup AP",
    };
    static constexpr int kIcons[7] = {0, 6, 1, 2, 3, 4, 5};
    const char* const* titles = en ? kTitlesEn : kTitlesTc;
    const char* values[7] = {
        DistrictDisplayName(dev.home_district, lang),
        en ? "English" : "繁體中文",
        val_ref,
        val_cyc,
        en ? (dev.alert_auto_jump ? "ON" : "OFF") : (dev.alert_auto_jump ? "開啟" : "關閉"),
        en ? "Run Now" : "立即執行",
        en ? "2x QR" : "雙 QR 碼",
    };

    for (int i = 0; i < 7; ++i) {
        const int y = 28 + i * 31;
        const bool sel = (i == selected_index);
        if (sel) {
            c.FillRoundRect(12, y, 376, 27, 4, true);
        } else {
            c.RoundRect(12, y, 376, 27, 4, true);
        }
        const bool ink = !sel;
        hk_icons::DrawSettingsIcon(c, 21, y + 7, kIcons[i], ink);

        // Right-aligned visual toggle switch for Alert Auto-Jump (row 4), or value pill
        if (i == 4) {
            const int tx = 342;
            const int ty = y + 6;
            const bool on = dev.alert_auto_jump;
            c.DrawTextTruncated(fonts_.f14, 42, y + 5, 255, titles[i], ink);
            if (sel) {
                c.RoundRect(tx, ty, 36, 15, 7, false);
                if (on) c.FillCircle(tx + 28, ty + 7, 5, false);
                else c.Circle(tx + 8, ty + 7, 5, false);
            } else {
                if (on) {
                    c.FillRoundRect(tx, ty, 36, 15, 7, true);
                    c.FillCircle(tx + 28, ty + 7, 5, false);
                } else {
                    c.RoundRect(tx, ty, 36, 15, 7, true);
                    c.FillCircle(tx + 8, ty + 7, 5, true);
                }
            }
            c.DrawTextRight(fonts_.f12, tx - 6, y + 7, values[i], ink);
        } else {
            const int vw = c.MeasureText(fonts_.f12, values[i]);
            const int pw = vw + 12;
            const int px = 380 - pw;
            c.DrawTextTruncated(fonts_.f14, 42, y + 5, std::max(120, px - 48), titles[i], ink);
            if (sel) {
                c.FillRoundRect(px, y + 5, pw, 17, 3, false);
                c.DrawTextCentered(fonts_.f12, px + pw / 2, y + 7, values[i], true);
            } else {
                c.RoundRect(px, y + 5, pw, 17, 3, true);
                c.DrawTextCentered(fonts_.f12, px + pw / 2, y + 7, values[i], true);
            }
        }
    }

    // Network status strip (y = 247..271)
    c.RoundRect(12, 247, 376, 24, 4, true);
    hk_icons::DrawWifiIcon(c, 20, 253, dev.wifi_connected, dev.wifi_rssi, true);
    std::string net_info =
        dev.wifi_connected
            ? ((en ? "Connected: " : "已連線：") + dev.wifi_ssid + "  (" + dev.ip_address + ")")
            : (en ? "Wi-Fi: Not connected (Select QR Setup AP above)"
                  : "Wi-Fi：尚未連線（可選上方 QR 配網熱點）");
    c.DrawTextTruncated(fonts_.f12, 39, 252, 342, net_info.c_str(), true);

    // Hardware keycap footer
    c.HLine(0, kFooterY, HkCanvas::kWidth, true);
    c.RoundRect(6, kFooterY + 2, 46, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 29, kFooterY + 3, "UP/DN", true);
    c.DrawText(fonts_.f12, 55, kFooterY + 3, en ? "Move" : "移動", true);

    c.RoundRect(92, kFooterY + 2, 22, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 103, kFooterY + 3, "OK", true);
    c.DrawText(fonts_.f12, 117, kFooterY + 3, en ? "Select" : "確認", true);

    const int hold_x = en ? 160 : 156;
    const int hold_w = en ? 54 : 42;
    c.RoundRect(hold_x, kFooterY + 2, hold_w, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, hold_x + hold_w / 2, kFooterY + 3,
                       en ? "Hold OK" : "長按OK", true);
    c.DrawText(fonts_.f12, hold_x + hold_w + 3, kFooterY + 3, en ? "Back" : "返回", true);

    c.RoundRect(298, kFooterY + 2, 42, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 319, kFooterY + 3, "DOWN", true);
    c.DrawText(fonts_.f12, 343, kFooterY + 3, en ? "Hold Off" : "長按關機", true);
}

void HkDashboardUi::RenderDistrictPicker(HkCanvas& c, int selected_district,
                                         HkLanguage lang) const {
    const bool en = (lang == HkLanguage::kEn);
    c.Clear(true);
    c.FillRect(0, 0, HkCanvas::kWidth, kHeaderH, true);
    c.DrawText(fonts_.f14, 8, 4,
               en ? "Select Home District · 18 HK" : "選擇本區分區 · 香港十八區", false);
    const int sel_idx = std::clamp(selected_district, 0, kHkDistrictCount - 1);
    const HkDistrictMeta& sel_m = GetHkDistrictMeta(sel_idx);
    const char* sel_name = DistrictDisplayName(sel_idx, lang);
    c.DrawTextRight(fonts_.f12, 394, 5, sel_name, false);

    // --- Left: Complete 18-District Compact List (x = 6..176, y = 27..278) ---
    constexpr int kListX = 6;
    constexpr int kListY = 27;
    constexpr int kListW = 170;
    constexpr int kListH = 251;
    c.RoundRect(kListX, kListY, kListW, kListH, 4, true);
    c.FillRect(kListX + 1, kListY + 1, kListW - 2, 15, true);
    c.DrawTextCentered(fonts_.f12, kListX + kListW / 2, kListY + 2,
                       en ? "HK · Kowloon · NT · Islands" : "港島 · 九龍 · 新界 · 離島",
                       false);

    constexpr int kRowH = 13;
    const int y0 = kListY + 17;
    for (int i = 0; i < kHkDistrictCount; ++i) {
        const int ry = y0 + i * kRowH;
        const HkDistrictMeta& m = GetHkDistrictMeta(i);
        const bool sel = (i == sel_idx);
        if (sel) {
            c.FillRect(kListX + 2, ry, kListW - 4, kRowH, true);
            c.DrawText(fonts_.f12, kListX + 5, ry, "▶", false);
        } else if (i == 4 || i == 9 || i == 17) {
            c.DashedHLine(kListX + 3, ry, kListW - 6, 1, 2, true);
        }
        if (en) {
            const char* rtag = "HK";
            if (m.region == HkRegionGroup::kKowloon) rtag = "KLN";
            else if (m.region == HkRegionGroup::kNewTerritories) rtag = "NT";
            else if (m.region == HkRegionGroup::kIslands) rtag = "ISL";
            c.DrawTextTruncated(fonts_.f12, kListX + 17, ry, kListW - 46, m.en_name, !sel);
            c.DrawTextRight(fonts_.f12, kListX + kListW - 5, ry, rtag, !sel);
        } else {
            c.DrawText(fonts_.f12, kListX + 17, ry, m.hko_name, !sel);
            c.DrawTextRight(fonts_.f12, kListX + kListW - 5, ry, m.temp_station_1, !sel);
        }
    }

    // --- Right Top: Live Hong Kong Map Highlighting Selected District (x = 182..394) ---
    constexpr int kMapX = 182;
    constexpr int kMapY = 27;
    constexpr int kMapW = 212;
    constexpr int kMapH = 186;
    c.RoundRect(kMapX, kMapY, kMapW, kMapH, 4, true);

    HkMapViewport vp;
    vp.x = kMapX + 8;
    vp.y = kMapY + 8;
    vp.width = kMapW - 16;
    vp.height = kMapH - 16;
    DrawHkCoastBase(c, vp, true);
    hk_icons::DrawCompassRose(c, kMapX + kMapW - 14, kMapY + 16);

    // Subtle dots for all 18 districts
    for (int i = 0; i < kHkDistrictCount; ++i) {
        if (i == sel_idx) continue;
        const HkDistrictMeta& m = GetHkDistrictMeta(i);
        int px = 0, py = 0;
        ProjectHkPoint(vp, m.lon, m.lat, &px, &py);
        c.FillCircle(px, py, 1, true);
    }

    // Bold target crosshair & callout pill on the selected district
    int sx = 0, sy = 0;
    ProjectHkPoint(vp, sel_m.lon, sel_m.lat, &sx, &sy);
    c.FillCircle(sx, sy, 7, false);
    c.Circle(sx, sy, 6, true);
    c.FillCircle(sx, sy, 3, true);
    c.HLine(sx - 10, sy, 4, true);
    c.HLine(sx + 7, sy, 4, true);
    c.VLine(sx, sy - 10, 4, true);
    c.VLine(sx, sy + 7, 4, true);

    const int pw = std::min(kMapW - 14, c.MeasureText(fonts_.f12, sel_name) + 10);
    const int bx = std::clamp(sx - pw / 2, kMapX + 6, kMapX + kMapW - pw - 6);
    const int by = (sy > kMapY + 46) ? (sy - 26) : (sy + 12);
    c.FillRoundRect(bx, by, pw, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, bx + pw / 2, by + 1, sel_name, false);

    // --- Right Bottom: Selected District & HKO Station Card (y = 217..278) ---
    c.RoundRect(kMapX, 217, kMapW, 61, 4, true);
    c.FillRect(kMapX + 5, 222, 3, 16, true);

    const char* reg_lbl = en ? "HK Island" : "香港島";
    if (sel_m.region == HkRegionGroup::kKowloon) reg_lbl = en ? "Kowloon" : "九龍";
    else if (sel_m.region == HkRegionGroup::kNewTerritories) reg_lbl = en ? "New Terr." : "新界";
    else if (sel_m.region == HkRegionGroup::kIslands) reg_lbl = en ? "Islands" : "離島";
    const int rlw = c.MeasureText(fonts_.f12, reg_lbl) + 10;
    c.FillRoundRect(kMapX + kMapW - rlw - 6, 222, rlw, 16, 3, true);
    c.DrawTextCentered(fonts_.f12, kMapX + kMapW - rlw / 2 - 6, 223, reg_lbl, false);
    c.DrawTextTruncated(fonts_.f16, kMapX + 13, 221, kMapW - rlw - 24, sel_name, true);

    c.HLine(kMapX + 6, 243, kMapW - 12, true);
    std::string st1 = std::string(en ? "Primary Stn: " : "主要測站：") +
                      DistrictPrimaryStation(sel_idx, lang);
    std::string st2 = std::string(en ? "Backup Stn: " : "後備測站：") +
                      DistrictSecondaryStation(sel_idx, lang);
    c.DrawTextTruncated(fonts_.f12, kMapX + 8, 247, kMapW - 16, st1.c_str(), true);
    c.DrawTextTruncated(fonts_.f12, kMapX + 8, 261, kMapW - 16, st2.c_str(), true);

    // Hardware keycap footer
    c.HLine(0, kFooterY, HkCanvas::kWidth, true);
    c.RoundRect(6, kFooterY + 2, 46, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 29, kFooterY + 3, "UP/DN", true);
    c.DrawText(fonts_.f12, 56, kFooterY + 3, en ? "Move Pin" : "移動地圖定位", true);

    c.RoundRect(160, kFooterY + 2, 22, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 171, kFooterY + 3, "OK", true);
    c.DrawText(fonts_.f12, 186, kFooterY + 3, en ? "Save & Back" : "儲存並返回", true);

    const int cancel_x = en ? 286 : 298;
    const int cancel_w = en ? 54 : 42;
    c.RoundRect(cancel_x, kFooterY + 2, cancel_w, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, cancel_x + cancel_w / 2, kFooterY + 3,
                       en ? "Hold OK" : "長按OK", true);
    c.DrawText(fonts_.f12, cancel_x + cancel_w + 4, kFooterY + 3, en ? "Cancel" : "取消", true);
}

void HkDashboardUi::RenderWifiPortalScreen(HkCanvas& c, const char* ap_ssid,
                                           const char* ap_ip,
                                           const char* status_msg,
                                           HkLanguage lang) const {
    const bool en = (lang == HkLanguage::kEn);
    c.Clear(true);
    c.FillRect(0, 0, HkCanvas::kWidth, kHeaderH, true);
    c.DrawText(fonts_.f14, 8, 4,
               en ? "Wi-Fi Quick Setup · Scan QR" : "Wi-Fi 快速配網設定 · 掃碼連接", false);
    hk_icons::DrawWifiIcon(c, 326, 6, true, -50, false);
    c.DrawTextRight(fonts_.f12, 394, 5, en ? "AP Mode" : "AP 熱點", false);

    const std::string ssid = (ap_ssid && ap_ssid[0] != '\0') ? ap_ssid : "ZECTRIX-HK-WX";
    const std::string ip = (ap_ip && ap_ip[0] != '\0') ? ap_ip : "192.168.4.1";
    // Standard Android/iOS Wi-Fi QR payload: auto-prompts "Join Network?" in 1 tap
    const std::string wifi_qr = "WIFI:T:nopass;S:" + ssid + ";;";
    const std::string url_str = "http://" + ip;

    // --- Left Card: Step ① Scan QR to Join Hotspot (x = 8..193, y = 29..246) ---
    constexpr int kCardY = 29;
    constexpr int kCardH = 217;
    constexpr int kCardW = 185;
    constexpr int kLeftX = 8;
    constexpr int kRightX = 207;
    constexpr int kLeftCx = kLeftX + kCardW / 2;
    constexpr int kRightCx = kRightX + kCardW / 2;

    c.RoundRect(kLeftX, kCardY, kCardW, kCardH, 5, true);
    c.FillRect(kLeftX + 1, kCardY + 1, kCardW - 2, 19, true);
    c.DrawTextCentered(fonts_.f14, kLeftCx, kCardY + 2,
                       en ? "① Scan to Join Wi-Fi" : "① 掃碼加入熱點", false);

    // 4 px/module Version-3 QR (29x29 = 116x116 px) with >= 16px (4-module) white quiet zone
    hk_qr::DrawQrCode(c, kLeftCx, 123, wifi_qr.c_str(), 4, 3);

    c.RoundRect(kLeftX + 14, 199, kCardW - 28, 20, 4, true);
    c.DrawTextCentered(fonts_.f14, kLeftCx, 201, ssid.c_str(), true);
    c.DrawTextCentered(fonts_.f12, kLeftCx, 224,
                       en ? "Open AP · Scan with camera" : "免密碼 · 相機掃描自動連線", true);

    // --- Center Directional Flow Arrow (Step ① -> Step ②) ---
    const HkPoint arrow[3] = {{196, 115}, {204, 123}, {196, 131}};
    c.FillPolygon(arrow, 3, true);

    // --- Right Card: Step ② Scan QR to Open Web Setup Page (x = 207..392) ---
    c.RoundRect(kRightX, kCardY, kCardW, kCardH, 5, true);
    c.FillRect(kRightX + 1, kCardY + 1, kCardW - 2, 19, true);
    c.DrawTextCentered(fonts_.f14, kRightCx, kCardY + 2,
                       en ? "② Open Setup Page" : "② 開啟設定網頁", false);

    // 4 px/module Version-2 QR (25x25 = 100x100 px) with >= 24px (6-module) white quiet zone
    hk_qr::DrawQrCode(c, kRightCx, 123, url_str.c_str(), 4, 4);

    c.RoundRect(kRightX + 14, 199, kCardW - 28, 20, 4, true);
    c.DrawTextCentered(fonts_.f14, kRightCx, 201, url_str.c_str(), true);
    c.DrawTextCentered(fonts_.f12, kRightCx, 224,
                       en ? "Scan if page does not open" : "未自動彈出時掃碼開啟", true);

    // --- Live Status Bar (y = 251..276) ---
    const char* bar_msg =
        (status_msg && status_msg[0] != '\0')
            ? status_msg
            : (en ? "Waiting for phone · Setup page opens automatically"
                  : "等待手機連線 · 加入熱點後會自動彈出設定網頁");
    c.FillRoundRect(8, 251, 384, 25, 4, true);
    c.DrawTextCentered(fonts_.f12, 200, 256, bar_msg, false);

    // --- Bottom Hardware Keycap Footer (y = 282..299) ---
    c.HLine(0, kFooterY, HkCanvas::kWidth, true);
    c.RoundRect(8, kFooterY + 2, 22, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 19, kFooterY + 3, "OK", true);
    c.DrawText(fonts_.f12, 34, kFooterY + 3,
               en ? "Back to Dashboard" : "返回天氣儀表板", true);

    c.RoundRect(256, kFooterY + 2, 42, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, 277, kFooterY + 3, "DOWN", true);
    c.DrawText(fonts_.f12, 302, kFooterY + 3, en ? "Hold 3s Off" : "長按3秒關機", true);
}

void HkDashboardUi::RenderShutdownScreen(HkCanvas& c, HkLanguage lang) const {
    const bool en = (lang == HkLanguage::kEn);
    c.Clear(true);
    // Desk-art E-Paper standby poster (persists cleanly with zero power draw)
    c.Rect(8, 8, 384, 284, true);
    c.Rect(11, 11, 378, 278, true);

    hk_icons::DrawPowerIcon(c, 200, 44, 15, true);
    c.DrawTextCentered(fonts_.f16, 200, 68,
                       en ? "HK Weather Dashboard · Power Off" : "香港天氣儀表板 · 已關機",
                       true);
    c.DrawTextCentered(fonts_.f12, 200, 92,
                       en ? "ZECTRIX NOTE 4  ·  Battery Power Safely Released"
                          : "ZECTRIX NOTE 4  ·  電池電源已安全釋放",
                       true);

    // Minimalist Hong Kong Victoria Harbour skyline illustration
    hk_icons::DrawHkSkyline(c, 32, 114, 336, 116, true);

    c.FillRoundRect(74, 240, 252, 22, 4, true);
    c.DrawTextCentered(fonts_.f12, 200, 245,
                       en ? "Press Side Power or Reset Button to Wake"
                          : "按下側邊電源鍵或重設鍵即可重新啟動",
                       false);
    c.DrawTextCentered(fonts_.f12, 200, 268, "HONG KONG OBSERVATORY DASHBOARD", true);
}
