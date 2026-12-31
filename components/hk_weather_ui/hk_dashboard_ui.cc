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

    static constexpr const char* kTabsTc[6] = {
        "①本區",
        "②九天",
        "③實時圖",
        "④雷暴",
        "⑤風暴圖",
        "⑥天文潮",
    };
    static constexpr const char* kTabsEn[6] = {
        "①Loc",
        "②9D",
        "③Map",
        "④Stm",
        "⑤Track",
        "⑥Tide",
    };
    const char* const* tabs = (lang == HkLanguage::kEn) ? kTabsEn : kTabsTc;

    int x = 3;
    for (int i = 0; i < 6; ++i) {
        const bool is_active = (static_cast<int>(active) == i);
        const int tw = c.MeasureText(fonts_.f12, tabs[i]);
        const int pill_w = tw + 4;
        if (is_active) {
            c.FillRoundRect(x, kFooterY + 2, pill_w, 15, 3, true);
            c.DrawText(fonts_.f12, x + 2, kFooterY + 3, tabs[i], false);
        } else {
            c.DrawText(fonts_.f12, x + 2, kFooterY + 3, tabs[i], true);
        }
        x += pill_w + 1;
        if (i < 5) {
            // Crisp compact vector chevron connector (›)
            const int cy = kFooterY + 9;
            c.Line(x, cy - 3, x + 2, cy, true);
            c.Line(x + 2, cy, x, cy + 3, true);
            x += 4;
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
        case HkPage::kStormTrack:
            RenderPage5StormTrack(c, wx, dev, ui.tc_detail_mode);
            break;
        case HkPage::kAstroTide:
            RenderPage6AstroTide(c, wx, dev, ui.tide_stations_mode);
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
// Page ③: 十八區實時地圖 (Hong Kong 18 Districts Live Map)
// ============================================================================
void HkDashboardUi::RenderPage3DistrictMap(HkCanvas& c, const HkWeatherData& wx,
                                           const HkDeviceStatus& dev,
                                           bool rainfall_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const char* title =
        en ? (rainfall_mode ? "③ 18-Dist Live Map · Rain" : "③ 18-Dist Live Map · Temp")
           : (rainfall_mode ? "③ 十八區實時地圖 · 60分雨量" : "③ 十八區實時地圖 · 氣溫");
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
// Page ⑤: 風暴路徑圖 (Hong Kong Observatory Tropical Cyclone Track Map)
// ============================================================================
void HkDashboardUi::RenderPage5StormTrack(HkCanvas& c, const HkWeatherData& wx,
                                          const HkDeviceStatus& dev,
                                          bool detail_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const bool has_storm = !wx.tc_track.storms.empty() && wx.tc_track.storms[0].valid;
    const HkWeatherData::TcStorm* primary = has_storm ? &wx.tc_track.storms[0] : nullptr;

    auto storm_name = [&](const HkWeatherData::TcStorm& st) -> std::string {
        if (en) return !st.en_name.empty() ? st.en_name : st.tc_name;
        return !st.tc_name.empty() ? st.tc_name : st.en_name;
    };

    std::string header;
    if (has_storm) {
        if (detail_mode) {
            header = std::string(en ? "⑤ TC Details · " : "⑤ 風暴詳情 · ") +
                     storm_name(*primary);
        } else {
            header = std::string(en ? "⑤ TC Track · " : "⑤ 風暴路徑 · ") +
                     storm_name(*primary) + " (" +
                     hk_weather::TcIntensityShortCode(primary->current.intensity) + ")";
        }
    } else {
        header = en ? (detail_mode ? "⑤ TC Signal Reference" : "⑤ Storm Track · W. Pacific")
                    : (detail_mode ? "⑤ 風暴路徑 · 風球分級參考" : "⑤ 風暴路徑圖 · 西北太平洋");
    }

    const std::string& fallback_t =
        has_storm && !primary->bulletin_time.empty()
            ? primary->bulletin_time
            : (!wx.tc_track.check_time.empty() ? wx.tc_track.check_time : wx.rhrread_update_time);

    if (detail_mode) {
        // ====================================================================
        // Mode 1: Active TC Bulletin + Coordinate Table, OR Calm HKO Signal Scale
        // ====================================================================
        DrawHeader(c, header.c_str(), dev, fallback_t, &wx);

        if (has_storm) {
            // Top Card: HKO Tropical Cyclone Bulletin / Summary (y = 28..122)
            c.RoundRect(6, 28, 388, 94, 4, true);
            c.FillRect(7, 29, 386, 16, true);
            char b_hdr[80];
            std::snprintf(b_hdr, sizeof(b_hdr),
                          en ? "%s (#%s) · %s · %d km/h"
                             : "%s (#%s) · %s · 中心風速 %d km/h",
                          storm_name(*primary).c_str(), primary->id.c_str(),
                          hk_weather::TcIntensityLabel(primary->current.intensity, lang),
                          primary->current.wind_kmh);
            c.DrawTextTruncated(fonts_.f12, 12, 30, 310, b_hdr, false);
            if (!primary->bulletin_time.empty()) {
                c.DrawTextRight(fonts_.f12, 388, 30, primary->bulletin_time.c_str(), false);
            }

            std::string bulletin;
            if (!wx.flw_tc_info.empty()) {
                bulletin = wx.flw_tc_info;
            } else if (!wx.tc_messages.empty()) {
                bulletin = wx.tc_messages[0];
            } else {
                char fb[320];
                const char* dir = CompassDirectionLabel(primary->bearing_from_hk_deg, lang);
                if (en) {
                    std::snprintf(fb, sizeof(fb),
                                  "%s %s is centered near %.1fN, %.1fE (%d km %s of HK). "
                                  "Max sustained wind %d km/h; forecast closest approach %d km.",
                                  hk_weather::TcIntensityLabel(primary->current.intensity, lang),
                                  storm_name(*primary).c_str(),
                                  primary->current.lat, primary->current.lon,
                                  primary->dist_hk_km, dir,
                                  primary->current.wind_kmh, primary->cpa_km);
                } else {
                    std::snprintf(fb, sizeof(fb),
                                  "%s「%s」現集結於北緯 %.1f 度、東經 %.1f 度（香港%s約 %d 公里），"
                                  "中心附近最高持續風速每小時 %d 公里，預測最近距離約 %d 公里。",
                                  hk_weather::TcIntensityLabel(primary->current.intensity, lang),
                                  storm_name(*primary).c_str(),
                                  primary->current.lat, primary->current.lon,
                                  dir, primary->dist_hk_km,
                                  primary->current.wind_kmh, primary->cpa_km);
                }
                bulletin = fb;
            }
            c.DrawTextWrapped(fonts_.f14, 12, 49, 376, 4, 2, bulletin.c_str(), true);

            // Bottom Card: Key Position & Forecast Track Table (y = 127..277)
            c.RoundRect(6, 127, 388, 150, 4, true);
            c.FillRect(7, 128, 386, 16, true);
            c.DrawText(fonts_.f12, 12, 129, en ? "Time (HKT)" : "香港時間", false);
            c.DrawText(fonts_.f12, 100, 129, en ? "Cat." : "級別", false);
            c.DrawText(fonts_.f12, 182, 129, en ? "Wind" : "風速", false);
            c.DrawText(fonts_.f12, 244, 129, en ? "Position" : "經緯度", false);
            c.DrawTextRight(fonts_.f12, 388, 129, en ? "To HK" : "距港", false);

            struct RowRef {
                const HkWeatherData::TcPoint* pt;
                bool is_now;
            };
            std::vector<RowRef> rows;
            rows.push_back({&primary->current, true});
            for (const auto& fp : primary->forecast) {
                if (fp.is_key_fix && rows.size() < 7) {
                    rows.push_back({&fp, false});
                }
            }

            constexpr int kRowY0 = 148;
            constexpr int kRowH = 18;
            for (size_t i = 0; i < rows.size(); ++i) {
                const int ry = kRowY0 + static_cast<int>(i) * kRowH;
                const auto& pt = *rows[i].pt;
                const int dist = DistanceKmFromHk(pt.lat, pt.lon);
                const bool highlight = rows[i].is_now || (dist == primary->cpa_km && !rows[i].is_now);
                if (rows[i].is_now) {
                    c.FillRect(8, ry, 384, kRowH - 1, true);
                } else if (i > 0) {
                    c.DashedHLine(10, ry, 380, 1, 3, true);
                }
                const bool ink = !rows[i].is_now;

                std::string tlbl = pt.time_hkt_short.empty()
                                       ? (rows[i].is_now ? (en ? "NOW" : "現時") : "--")
                                       : pt.time_hkt_short;
                c.DrawTextTruncated(fonts_.f12, 12, ry + 2, 86, tlbl.c_str(), ink);
                c.DrawTextTruncated(fonts_.f12, 100, ry + 2, 78,
                                    hk_weather::TcIntensityLabel(pt.intensity, lang), ink);
                char wbuf[20];
                if (pt.wind_kmh > 0) std::snprintf(wbuf, sizeof(wbuf), "%d km/h", pt.wind_kmh);
                else std::snprintf(wbuf, sizeof(wbuf), "--");
                c.DrawText(fonts_.f12, 182, ry + 2, wbuf, ink);

                char cbuf[28];
                std::snprintf(cbuf, sizeof(cbuf), "%.1fN %.1fE", pt.lat, pt.lon);
                c.DrawText(fonts_.f12, 244, ry + 2, cbuf, ink);

                char dbuf[20];
                std::snprintf(dbuf, sizeof(dbuf), highlight && !rows[i].is_now ? "*%dkm" : "%dkm", dist);
                c.DrawTextRight(fonts_.f12, 388, ry + 2, dbuf, ink);
            }
        } else {
            // Calm Season Mode 1: Basin Status + Official HKO TC Signal Scale Reference
            c.RoundRect(6, 28, 388, 66, 4, true);
            c.FillRect(7, 29, 386, 16, true);
            c.DrawText(fonts_.f12, 12, 30,
                       en ? "HKO Western Pacific & SCS Monitoring" : "香港天文台熱帶氣旋監測狀態",
                       false);
            c.DrawTextRight(fonts_.f12, 388, 30,
                            wx.tc_track.checked ? (en ? "Live XML" : "已連線監察")
                                                : (en ? "Pending" : "待同步"),
                            false);
            hk_icons::DrawShieldCheck(c, 14, 52, true);
            c.DrawText(fonts_.f14, 30, 50,
                       en ? "No tropical cyclone track issued by HKO"
                          : "西北太平洋及南海現時沒有熱帶氣旋",
                       true);
            c.DrawTextTruncated(
                fonts_.f12, 14, 72, 372,
                en ? "Auto-tracks HKO tc_list.xml with 400 & 800 km HK alert rings"
                   : "自動監察天文台 tc_list.xml，有熱帶氣旋即繪製實時及預測路徑",
                true);

            // Official HKO Tropical Cyclone Signal Scale (5 tiers, y = 99..277)
            c.RoundRect(6, 99, 388, 178, 4, true);
            c.FillRect(7, 100, 386, 16, true);
            c.DrawText(fonts_.f12, 12, 101,
                       en ? "Official HKO Tropical Cyclone Warning Signal Scale"
                          : "香港天文台熱帶氣旋警告信號分級參考",
                       false);

            struct SigRow {
                const char* code;
                const char* tc_name;
                const char* tc_desc;
                const char* en_name;
                const char* en_desc;
            };
            static constexpr SigRow kSigRows[5] = {
                {"TC1",   "一號戒備", "熱帶氣旋集結香港約 800 公里內，可能影響本港",
                          "No. 1 Standby", "TC within ~800 km of HK; may affect HK"},
                {"TC3",   "三號強風", "本港普遍吹強風，持續風速 41–62 km/h",
                          "No. 3 Strong",  "Strong winds expected: 41–62 km/h"},
                {"TC8NE", "八號烈風", "本港吹烈風或暴風，持續風速 63–117 km/h",
                          "No. 8 Gale",    "Gale or storm force: 63–117 km/h"},
                {"TC9",   "九號增強", "烈風或暴風風力現正或將會顯著加強",
                          "No. 9 Incr.",   "Gale/storm wind increasing significantly"},
                {"TC10",  "十號颶風", "本港吹颶風，持續風速達 118 km/h 或以上",
                          "No. 10 Hurr.",  "Hurricane force wind: 118+ km/h"},
            };

            constexpr int kY0 = 120;
            constexpr int kStep = 31;
            for (int i = 0; i < 5; ++i) {
                const int ry = kY0 + i * kStep;
                if (i > 0) c.DashedHLine(12, ry - 2, 376, 1, 3, true);
                hk_icons::DrawHkoWarningIcon(c, 12, ry + 1, 24, "WTCSGNL", kSigRows[i].code);
                c.DrawText(fonts_.f14, 42, ry + 5,
                           en ? kSigRows[i].en_name : kSigRows[i].tc_name, true);
                c.DrawTextTruncated(fonts_.f12, en ? 136 : 108, ry + 6,
                                    en ? 252 : 280,
                                    en ? kSigRows[i].en_desc : kSigRows[i].tc_desc, true);
            }
        }

        DrawBottomNav(c, HkPage::kStormTrack, en ? "Map" : "地圖", lang);
        return;
    }

    // ========================================================================
    // Mode 0 (Default): South China Sea / Western Pacific Storm Track Map
    // ========================================================================
    constexpr int kMapX = 4;
    constexpr int kMapY = 27;
    constexpr int kMapW = 264;
    constexpr int kMapH = 252;

    // Auto-frame map viewport around Hong Kong + 800 km ring + active storm track
    HkMapViewport vp;
    vp.x = kMapX + 2;
    vp.y = kMapY + 2;
    vp.width = kMapW - 4;
    vp.height = kMapH - 22;  // Reserve bottom 18 px for clean legend bar
    vp.lon_min = 105.0f;
    vp.lon_max = 130.5f;
    vp.lat_min = 11.5f;
    vp.lat_max = 28.5f;

    if (has_storm) {
        // Ensure Hong Kong + 400km/800km context + full storm past/current/forecast track fit
        float lo_lon = 114.1742f - 6.5f;
        float hi_lon = 114.1742f + 8.0f;
        float lo_lat = 22.3019f - 7.5f;
        float hi_lat = 22.3019f + 4.5f;

        auto include_pt = [&](float lon, float lat) {
            lo_lon = std::min(lo_lon, lon - 2.5f);
            hi_lon = std::max(hi_lon, lon + 2.5f);
            lo_lat = std::min(lo_lat, lat - 2.5f);
            hi_lat = std::max(hi_lat, lat + 2.5f);
        };
        include_pt(primary->current.lon, primary->current.lat);
        for (const auto& pt : primary->past) include_pt(pt.lon, pt.lat);
        for (const auto& pt : primary->forecast) include_pt(pt.lon, pt.lat);

        vp.lon_min = std::clamp(lo_lon, 102.0f, 110.0f);
        vp.lon_max = std::clamp(hi_lon, 124.0f, 142.0f);
        vp.lat_min = std::clamp(lo_lat, 6.0f, 16.0f);
        vp.lat_max = std::clamp(hi_lat, 26.0f, 33.0f);
    }

    // 1. Draw regional coastlines FIRST (then clip cleanly outside map frame!)
    size_t poly_count = 0;
    const HkGeoPolygon* polys = GetScsCoastPolygons(&poly_count);
    std::vector<HkPoint> pts;
    for (size_t p = 0; p < poly_count; ++p) {
        pts.resize(polys[p].count);
        for (size_t i = 0; i < polys[p].count; ++i) {
            ProjectGeoPoint(vp, polys[p].points[i].lon, polys[p].points[i].lat,
                            &pts[i].x, &pts[i].y);
        }
        if (polys[p].filled) {
            c.FillPolygon(pts.data(), pts.size(), false);
            c.FillPolygonDither(pts.data(), pts.size(), HkDitherMode::kSparse12);
        }
        c.DrawPolyline(pts.data(), pts.size(), true, true);
    }

    // 2. Subtle lat/lon graticule lines (15N, 20N, 25N; 110E, 115E, 120E, 125E)
    for (int lat_g = 10; lat_g <= 30; lat_g += 5) {
        if (lat_g < vp.lat_min || lat_g > vp.lat_max) continue;
        int gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
        ProjectGeoPoint(vp, vp.lon_min, static_cast<float>(lat_g), &gx0, &gy0);
        ProjectGeoPoint(vp, vp.lon_max, static_cast<float>(lat_g), &gx1, &gy1);
        if (gy0 > kMapY + 18 && gy0 < kMapY + kMapH - 22) {
            c.DashedHLine(kMapX + 2, gy0, kMapW - 4, 1, 7, true);
        }
    }
    for (int lon_g = 105; lon_g <= 135; lon_g += 5) {
        if (lon_g < vp.lon_min || lon_g > vp.lon_max) continue;
        int gx0 = 0, gy0 = 0;
        ProjectGeoPoint(vp, static_cast<float>(lon_g), vp.lat_max, &gx0, &gy0);
        if (gx0 > kMapX + 16 && gx0 < kMapX + kMapW - 12) {
            c.DashedVLine(gx0, kMapY + 2, kMapH - 22, 1, 7, true);
        }
    }

    // 3. Official HKO 400 km & 800 km Alert Range Rings centered on Hong Kong
    auto draw_range_ring = [&](double radius_km, int dash_mod, const char* lbl) {
        constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;
        constexpr double kHkLat = 22.3019;
        constexpr double kHkLon = 114.1742;
        const double dlat_deg = radius_km / 111.32;
        const double dlon_deg = radius_km / (111.32 * std::cos(kHkLat * kDeg2Rad));
        constexpr int kSegs = 72;
        int prev_x = 0, prev_y = 0;
        for (int s = 0; s <= kSegs; ++s) {
            const double ang = (2.0 * 3.14159265358979323846 * s) / kSegs;
            const float lat = static_cast<float>(kHkLat + dlat_deg * std::sin(ang));
            const float lon = static_cast<float>(kHkLon + dlon_deg * std::cos(ang));
            int px = 0, py = 0;
            ProjectGeoPoint(vp, lon, lat, &px, &py);
            if (s > 0 && ((s % dash_mod) != 0)) {
                c.Line(prev_x, prev_y, px, py, true);
            }
            prev_x = px;
            prev_y = py;
        }
        // Small crisp haloed range tag centered along open-water due-south (6 o'clock) arc
        // Well clear of Hainan (west) and Luzon (east)!
        int lx = 0, ly = 0;
        ProjectGeoPoint(vp,
                        static_cast<float>(kHkLon + dlon_deg * 0.04),
                        static_cast<float>(kHkLat - dlat_deg * 0.99),
                        &lx, &ly);
        if (lx > kMapX + 24 && lx < kMapX + kMapW - 26 &&
            ly > kMapY + 24 && ly < kMapY + kMapH - 28) {
            const int lw = c.MeasureText(fonts_.f12, lbl);
            c.FillRect(lx - lw / 2 - 2, ly - 6, lw + 4, 12, false);
            c.DrawTextCentered(fonts_.f12, lx, ly - 6, lbl, true);
        }
    };
    draw_range_ring(800.0, 2, "800km");
    draw_range_ring(400.0, 3, "400km");

    // 4. Regional geographic reference labels (Hainan, Taiwan, Luzon)
    auto draw_geo_lbl = [&](float lon, float lat, const char* tc_lbl, const char* en_lbl) {
        int lx = 0, ly = 0;
        ProjectGeoPoint(vp, lon, lat, &lx, &ly);
        const char* txt = en ? en_lbl : tc_lbl;
        const int lw = c.MeasureText(fonts_.f12, txt);
        if (lx - lw / 2 > kMapX + 4 && lx + lw / 2 < kMapX + kMapW - 4 &&
            ly > kMapY + 22 && ly < kMapY + kMapH - 30) {
            c.FillRect(lx - lw / 2 - 1, ly - 6, lw + 2, 12, false);
            c.DrawTextCentered(fonts_.f12, lx, ly - 6, txt, true);
        }
    };
    draw_geo_lbl(109.8f, 19.2f, "海南", "Hainan");
    draw_geo_lbl(121.0f, 23.8f, "台灣", "Taiwan");
    draw_geo_lbl(121.3f, 16.0f, "呂宋", "Luzon");

    // 5. Compute Hong Kong marker & collision-aware pill placement (drawn cleanly over track lines)
    int hk_x = 0, hk_y = 0;
    ProjectGeoPoint(vp, 114.1742f, 22.3019f, &hk_x, &hk_y);
    const char* hk_lbl = en ? "HK" : "香港";
    const int hk_hw = c.MeasureText(fonts_.f12, hk_lbl);
    bool nw_occupied = false;
    if (has_storm) {
        auto check_nw = [&](float lon, float lat) {
            int px = 0, py = 0;
            ProjectGeoPoint(vp, lon, lat, &px, &py);
            if (px >= hk_x - hk_hw - 26 && px <= hk_x + 4 &&
                py >= hk_y - 26 && py <= hk_y + 8) {
                nw_occupied = true;
            }
        };
        check_nw(primary->current.lon, primary->current.lat);
        for (const auto& pt : primary->forecast) check_nw(pt.lon, pt.lat);
    }
    const int hk_pill_w = hk_hw + 6;
    const int hk_pill_h = 13;
    const int hk_pill_x = nw_occupied ? (hk_x + 7) : (hk_x - hk_hw - 10);
    const int hk_pill_y = hk_y - 16;

    // 6. Plot active Tropical Cyclone track(s): Past (solid) -> Now (cyclone) -> Forecast (dashed)
    auto draw_storm_track = [&](const HkWeatherData::TcStorm& st, bool is_primary) {
        auto draw_thick_seg = [&](int x0, int y0, int x1, int y1, bool dashed) {
            if (!dashed) {
                c.ThickLine(x0, y0, x1, y1, is_primary ? 2 : 1, true);
                return;
            }
            const int dx = x1 - x0;
            const int dy = y1 - y0;
            const int steps = std::max(1, static_cast<int>(std::hypot(dx, dy)));
            for (int i = 0; i <= steps; ++i) {
                if ((i % 7) < 4) {
                    const int px = x0 + (dx * i) / steps;
                    const int py = y0 + (dy * i) / steps;
                    c.Pixel(px, py, true);
                    if (is_primary) {
                        c.Pixel(px + 1, py, true);
                        c.Pixel(px, py + 1, true);
                    }
                }
            }
        };

        // Past track polyline -> current
        int cur_x = 0, cur_y = 0;
        ProjectGeoPoint(vp, st.current.lon, st.current.lat, &cur_x, &cur_y);

        if (!st.past.empty()) {
            int px0 = 0, py0 = 0;
            ProjectGeoPoint(vp, st.past[0].lon, st.past[0].lat, &px0, &py0);
            for (size_t i = 1; i < st.past.size(); ++i) {
                int px1 = 0, py1 = 0;
                ProjectGeoPoint(vp, st.past[i].lon, st.past[i].lat, &px1, &py1);
                draw_thick_seg(px0, py0, px1, py1, false);
                px0 = px1;
                py0 = py1;
            }
            draw_thick_seg(px0, py0, cur_x, cur_y, false);
        }

        // Forecast track dashed polyline from current -> forecast points
        if (!st.forecast.empty()) {
            int fx0 = cur_x, fy0 = cur_y;
            for (size_t i = 0; i < st.forecast.size(); ++i) {
                int fx1 = 0, fy1 = 0;
                ProjectGeoPoint(vp, st.forecast[i].lon, st.forecast[i].lat, &fx1, &fy1);
                draw_thick_seg(fx0, fy0, fx1, fy1, true);
                fx0 = fx1;
                fy0 = fy1;
            }
        }

        // Key past markers (small solid dots)
        for (const auto& pt : st.past) {
            if (!pt.is_key_fix) continue;
            int px = 0, py = 0;
            ProjectGeoPoint(vp, pt.lon, pt.lat, &px, &py);
            c.FillCircle(px, py, 3, false);
            c.FillCircle(px, py, 2, true);
        }

        // Key forecast markers (crisp hollow white circles + non-overlapping unique day tag)
        int last_lbl_x = -999, last_lbl_y = -999;
        std::string last_day_lbl;
        for (const auto& fp : st.forecast) {
            if (!fp.is_key_fix) continue;
            int fx = 0, fy = 0;
            ProjectGeoPoint(vp, fp.lon, fp.lat, &fx, &fy);
            c.FillCircle(fx, fy, 4, false);
            c.Circle(fx, fy, 3, true);
            c.FillCircle(fx, fy, 2, false);
            if (is_primary && !fp.day_label.empty() && fp.day_label != last_day_lbl &&
                (std::abs(fx - last_lbl_x) >= 24 || std::abs(fy - last_lbl_y) >= 14)) {
                std::string dl = en ? (fp.day_label + "d") : (fp.day_label + "日");
                const int dw = c.MeasureText(fonts_.f12, dl.c_str());
                // Keep clear of left latitude labels ("25N" etc. occupy kMapX+4..kMapX+26)
                const int tx = std::clamp(fx - dw / 2, kMapX + 29, kMapX + kMapW - dw - 6);
                int ty = fy - 17;
                // Avoid colliding with the HK pill; if above overlaps HK pill, flip cleanly below circle
                const bool hits_hk =
                    (tx < hk_pill_x + hk_pill_w + 2 && tx + dw + 2 > hk_pill_x - 2 &&
                     ty < hk_pill_y + hk_pill_h + 2 && ty + 12 > hk_pill_y - 2);
                if (hits_hk || ty < kMapY + 22) {
                    ty = fy + 6;
                }
                ty = std::clamp(ty, kMapY + 22, kMapY + kMapH - 32);
                c.FillRect(tx - 1, ty, dw + 2, 12, false);
                c.DrawText(fonts_.f12, tx, ty, dl.c_str(), true);
                last_lbl_x = fx;
                last_lbl_y = fy;
                last_day_lbl = fp.day_label;
            }
        }

        // Current typhoon spiral eye on top
        hk_icons::DrawCycloneMarker(c, cur_x, cur_y, is_primary ? 5 : 4);
    };

    if (has_storm) {
        // Draw secondary storm first (if any), then primary storm on top
        for (size_t i = wx.tc_track.storms.size(); i > 0; --i) {
            if (wx.tc_track.storms[i - 1].valid) {
                draw_storm_track(wx.tc_track.storms[i - 1], (i - 1) == 0);
            }
        }
    }

    // Draw Hong Kong star + haloed pill cleanly on top of coastlines/track lines
    hk_icons::DrawHkStarMarker(c, hk_x, hk_y);
    c.FillRoundRect(hk_pill_x - 1, hk_pill_y - 1, hk_pill_w + 2, hk_pill_h + 2, 3, false);
    c.FillRoundRect(hk_pill_x, hk_pill_y, hk_pill_w, hk_pill_h, 2, true);
    c.DrawText(fonts_.f12, hk_pill_x + 3, hk_pill_y + 1, hk_lbl, false);

    // 7. Cleanly clip everything outside the Left Map bounding rectangle before overlays!
    c.FillRect(0, 0, HkCanvas::kWidth, kMapY, false);
    c.FillRect(0, kMapY, kMapX, kMapH, false);
    c.FillRect(kMapX + kMapW, kMapY, HkCanvas::kWidth - (kMapX + kMapW), kMapH, false);
    c.FillRect(0, kMapY + kMapH, HkCanvas::kWidth, HkCanvas::kHeight - (kMapY + kMapH), false);

    // Map border, header chip, compass rose, and bottom legend bar
    c.RoundRect(kMapX, kMapY, kMapW, kMapH, 4, true);
    const char* map_chip = en ? "W. Pacific · S. China Sea" : "西北太平洋 · 南海";
    const int chip_w = std::max(108, c.MeasureText(fonts_.f12, map_chip) + 12);
    c.FillRoundRect(kMapX + 5, kMapY + 4, chip_w, 15, 3, true);
    c.DrawTextCentered(fonts_.f12, kMapX + 5 + chip_w / 2, kMapY + 5, map_chip, false);
    hk_icons::DrawCompassRose(c, kMapX + kMapW - 14, kMapY + 18);

    // Crisp lat/lon coordinate labels tucked inside left/bottom edges
    for (int lat_g = 15; lat_g <= 25; lat_g += 5) {
        if (lat_g < vp.lat_min + 1.0f || lat_g > vp.lat_max - 1.0f) continue;
        int gx = 0, gy = 0;
        ProjectGeoPoint(vp, vp.lon_min, static_cast<float>(lat_g), &gx, &gy);
        if (gy > kMapY + 24 && gy < kMapY + kMapH - 26) {
            char lb[8];
            std::snprintf(lb, sizeof(lb), "%dN", lat_g);
            const int lw = c.MeasureText(fonts_.f12, lb);
            c.FillRect(kMapX + 3, gy - 6, lw + 2, 11, false);
            c.DrawText(fonts_.f12, kMapX + 4, gy - 6, lb, true);
        }
    }

    // Bottom legend bar inside map frame (y = kMapY + kMapH - 18)
    c.FillRect(kMapX + 2, kMapY + kMapH - 17, kMapW - 4, 15, false);
    c.HLine(kMapX, kMapY + kMapH - 18, kMapW, true);
    const int leg_y = kMapY + kMapH - 15;
    if (has_storm) {
        int lx = kMapX + 6;
        c.FillCircle(lx + 3, leg_y + 6, 2, true);
        lx += 8;
        lx += c.DrawText(fonts_.f12, lx, leg_y, en ? "Past" : "過去", true) + 9;
        c.FillCircle(lx + 3, leg_y + 6, 3, true);
        c.Pixel(lx + 3, leg_y + 6, false);
        lx += 9;
        lx += c.DrawText(fonts_.f12, lx, leg_y, en ? "Now" : "現時", true) + 9;
        c.Circle(lx + 3, leg_y + 6, 3, true);
        lx += 9;
        lx += c.DrawText(fonts_.f12, lx, leg_y, en ? "Fcst" : "預測", true) + 9;
        c.DashedHLine(lx, leg_y + 6, 12, 2, 2, true);
        c.DrawText(fonts_.f12, lx + 14, leg_y, "400/800km", true);
    } else {
        c.DrawTextTruncated(fonts_.f12, kMapX + 8, leg_y, kMapW - 14,
                            en ? "◆ HK · Dashed: 400 / 800 km Rings"
                               : "◆ 香港中心 · 虛線圈：400 / 800 公里警戒線",
                            true);
    }

    // 8. Draw Header & Bottom Nav on clean outer frame
    DrawHeader(c, header.c_str(), dev, fallback_t, &wx);

    // 9. Right Telemetry Sidebar (x = 272..396, y = 27..279, w = 124, h = 252)
    constexpr int kSideX = 272;
    constexpr int kSideY = 27;
    constexpr int kSideW = 124;
    constexpr int kSideH = 252;
    c.RoundRect(kSideX, kSideY, kSideW, kSideH, 4, true);
    c.FillRect(kSideX + 1, kSideY + 1, kSideW - 2, 16, true);

    if (has_storm) {
        std::string shdr = storm_name(*primary);
        if (!primary->id.empty()) shdr += " #" + primary->id;
        c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 2, shdr.c_str(), false);

        // Intensity badge
        const char* ilbl = hk_weather::TcIntensityLabel(primary->current.intensity, lang);
        const bool severe_tc = (primary->current.intensity >= 5);
        if (severe_tc) {
            c.FillRoundRect(kSideX + 6, kSideY + 21, kSideW - 12, 17, 3, true);
            c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 23, ilbl, false);
        } else {
            c.RoundRect(kSideX + 6, kSideY + 21, kSideW - 12, 17, 3, true);
            c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 23, ilbl, true);
        }

        // Max sustained center wind
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 42,
                   en ? "Max Wind" : "中心風速", true);
        char wbuf[24];
        if (primary->current.wind_kmh > 0) {
            std::snprintf(wbuf, sizeof(wbuf), "%d km/h", primary->current.wind_kmh);
        } else {
            std::snprintf(wbuf, sizeof(wbuf), "-- km/h");
        }
        c.DrawTextCentered(fonts_.f16, kSideX + kSideW / 2, kSideY + 56, wbuf, true);

        c.DashedHLine(kSideX + 6, kSideY + 77, kSideW - 12, 2, 2, true);

        // Distance & bearing from HK + Lat/Lon
        const char* dir = CompassDirectionLabel(primary->bearing_from_hk_deg, lang);
        char dbuf[36];
        if (en) {
            std::snprintf(dbuf, sizeof(dbuf), "HK %s %d km", dir, primary->dist_hk_km);
        } else {
            std::snprintf(dbuf, sizeof(dbuf), "香港%s %dkm", dir, primary->dist_hk_km);
        }
        c.DrawTextTruncated(fonts_.f14, kSideX + 6, kSideY + 81, kSideW - 12, dbuf, true);

        char cbuf[32];
        std::snprintf(cbuf, sizeof(cbuf), "%.1f°N %.1f°E",
                      primary->current.lat, primary->current.lon);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 99, cbuf, true);
        if (!primary->current.time_hkt_short.empty()) {
            c.DrawText(fonts_.f12, kSideX + 6, kSideY + 114,
                       primary->current.time_hkt_short.c_str(), true);
        }

        // Highlighted Closest Point of Approach (CPA) strip
        c.RoundRect(kSideX + 5, kSideY + 131, kSideW - 10, 29, 3, true);
        char cpa1[32];
        std::snprintf(cpa1, sizeof(cpa1),
                      en ? "Closest %d km" : "預測最近 %dkm", primary->cpa_km);
        c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 133, cpa1, true);
        if (!primary->cpa_time_hkt.empty()) {
            c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 146,
                               primary->cpa_time_hkt.c_str(), true);
        }

        // Upcoming forecast timeline (up to 4 timed fixes)
        c.HLine(kSideX, kSideY + 166, kSideW, true);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 169,
                   en ? "Forecast Track" : "預測路徑時刻", true);
        int fy = kSideY + 185;
        int shown = 0;
        for (const auto& fp : primary->forecast) {
            if (!fp.is_key_fix || shown >= 4) continue;
            if (shown > 0) c.DashedHLine(kSideX + 6, fy - 2, kSideW - 12, 1, 3, true);
            std::string ts = fp.time_hkt_short.size() >= 8
                                 ? fp.time_hkt_short.substr(0, 8)
                                 : fp.time_hkt_short;
            c.DrawText(fonts_.f12, kSideX + 5, fy, ts.c_str(), true);
            char rv[20];
            if (fp.wind_kmh > 0) {
                std::snprintf(rv, sizeof(rv), "%s %d",
                              hk_weather::TcIntensityShortCode(fp.intensity), fp.wind_kmh);
            } else {
                std::snprintf(rv, sizeof(rv), "%s",
                              hk_weather::TcIntensityShortCode(fp.intensity));
            }
            c.DrawTextRight(fonts_.f12, kSideX + kSideW - 5, fy, rv, true);
            fy += 16;
            ++shown;
        }
    } else {
        // Calm-season sidebar
        c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 2,
                           en ? "TC Monitoring" : "風暴監測狀態", false);

        c.RoundRect(kSideX + 6, kSideY + 22, kSideW - 12, 34, 4, true);
        hk_icons::DrawShieldCheck(c, kSideX + 12, kSideY + 32, true);
        c.DrawText(fonts_.f14, kSideX + 28, kSideY + 31,
                   en ? "All Clear" : "無熱帶氣旋", true);

        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 63,
                   en ? "TC Signal:" : "熱帶氣旋信號：", true);
        c.DrawTextTruncated(fonts_.f12, kSideX + 6, kSideY + 78, kSideW - 12,
                            en ? "None in force" : "現時無風球生效", true);

        c.DashedHLine(kSideX + 6, kSideY + 97, kSideW - 12, 2, 2, true);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 102,
                   en ? "HKO Alert Rings:" : "天文台警戒範圍：", true);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 118,
                   en ? "800km: Standby" : "800km 一號警戒", true);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 133,
                   en ? "400km: Inner" : "400km 鄰近戒備", true);

        c.DashedHLine(kSideX + 6, kSideY + 148, kSideW - 12, 2, 2, true);
        c.DrawText(fonts_.f12, kSideX + 6, kSideY + 152,
                   en ? "HK Wind:" : "本港風勢預測：", true);
        const std::string wind_txt =
            (wx.has_fnd && wx.forecast[0].valid && !wx.forecast[0].wind.empty())
                ? wx.forecast[0].wind
                : (en ? "Moderate winds" : "吹和緩至清勁風");
        c.DrawTextWrapped(fonts_.f12, kSideX + 6, kSideY + 167, kSideW - 12, 4, 2,
                          wind_txt.c_str(), true);

        c.HLine(kSideX, kSideY + 227, kSideW, true);
        c.DrawTextCentered(fonts_.f12, kSideX + kSideW / 2, kSideY + 232,
                           en ? "Source: HKO XML" : "來源：香港天文台", true);
    }

    DrawBottomNav(c, HkPage::kStormTrack,
                  en ? (has_storm ? "Info" : "Scale")
                     : (has_storm ? "詳情" : "分級"),
                  lang);
}

// ============================================================================
// Page ⑥: 天文及潮位 (Unified 24h Sky-Meets-Sea Horizon + HK 7-Station Tide Map)
// ============================================================================
void HkDashboardUi::RenderPage6AstroTide(HkCanvas& c, const HkWeatherData& wx,
                                         const HkDeviceStatus& dev,
                                         bool stations_mode) const {
    const HkLanguage lang = dev.language;
    const bool en = (lang == HkLanguage::kEn);
    const HkAstroTideData& td = wx.astro_tide;

    const int st_idx =
        (td.has_hlt || td.has_hhot)
            ? std::clamp(td.station_index, 0, kHkTideStationCount - 1)
            : NearestTideStationForDistrict(dev.home_district);

    const int now_min =
        dev.time_valid ? hk_weather::ParseHHMMMinutes(dev.clock_hhmm) : -1;
    const bool has_now = (now_min >= 0);

    // Ensure lunar phase is always fresh for the current date & hour (even offline)
    HkMoonDay moon = td.moon_today;
    const int ref_y = dev.year >= 2024 ? dev.year : (wx.rhrread_year >= 2024 ? wx.rhrread_year : 2026);
    const int ref_m = dev.year >= 2024 ? dev.month : (wx.rhrread_year >= 2024 ? wx.rhrread_month : 12);
    const int ref_d = dev.year >= 2024 ? dev.day : (wx.rhrread_year >= 2024 ? wx.rhrread_day : 31);
    if (!moon.valid || moon.year != ref_y || moon.month != ref_m || moon.day != ref_d) {
        hk_weather::ComputeHkMoonPhase(ref_y, ref_m, ref_d, has_now ? now_min : 12 * 60, &moon);
    }

    // Ensure today's sunrise/transit/sunset is always ready (HKO SRS or NOAA HK fallback)
    HkSunDay sun = wx.sun_today;
    if (!sun.valid) {
        hk_weather::ComputeHkSunDay(ref_y, ref_m, ref_d, &sun);
    }

    std::string header;
    if (stations_mode) {
        header = en ? "⑥ Live Tides · 7 HK Stations" : "⑥ 實時潮位 · 全港七站地圖";
    } else {
        header = std::string(en ? "⑥ Astro & Tide · " : "⑥ 天文及潮位 · ") +
                 TideStationName(st_idx, lang);
    }
    const std::string& fallback_t =
        !td.live_update_time.empty() ? td.live_update_time : wx.rhrread_update_time;
    DrawHeader(c, header.c_str(), dev, fallback_t, &wx);

    if (stations_mode) {
        // ====================================================================
        // Mode 1: Hong Kong 7-Station Real-Time Tide Map + Full-Height Sidebar
        // ====================================================================
        constexpr int kMapX = 4;
        constexpr int kMapY = 27;
        constexpr int kMapW = 264;
        constexpr int kMapH = 251;
        c.RoundRect(kMapX, kMapY, kMapW, kMapH, 4, true);

        HkMapViewport vp;
        vp.x = kMapX + 6;
        vp.y = kMapY + 14;
        vp.width = kMapW - 12;
        vp.height = kMapH - 34;

        // Hong Kong coastline polygons with clean stippled land fill (matches Page ③)
        DrawHkCoastBase(c, vp, true);

        // Map top-left badge & North compass rose
        const char* map_badge = en ? "Live Tide Height (mCD)" : "實時潮位 (海圖基準m)";
        const int mbw = std::max(122, c.MeasureText(fonts_.f12, map_badge) + 12);
        c.FillRoundRect(kMapX + 5, kMapY + 4, mbw, 15, 3, true);
        c.DrawTextCentered(fonts_.f12, kMapX + 5 + mbw / 2, kMapY + 5, map_badge, false);
        hk_icons::DrawCompassRose(c, kMapX + kMapW - 15, kMapY + 18);

        // Exact WGS84 coordinates + tailored non-overlapping callout offsets for all 7 HKO gauges
        struct TidePin {
            int idx;        // 0=QUB, 1=TPK, 2=TMW, 3=TBT, 4=SPW, 5=TAO, 6=WAG
            float lon;
            float lat;
            int dx;
            int dy;
        };
        static constexpr TidePin kPins[kHkTideStationCount] = {
            {0, 114.213f, 22.291f, -34, -28},  // QUB 鰂魚涌
            {1, 114.184f, 22.443f, -18, -32},  // TPK 大埔滘
            {2, 114.289f, 22.268f, -16, -24},  // TMW 大廟灣
            {3, 114.014f, 22.487f, -54, -22},  // TBT 尖鼻咀
            {4, 113.895f, 22.220f, -10,  16},  // SPW 石壁
            {5, 113.854f, 22.255f,  -8, -32},  // TAO 大澳
            {6, 114.302f, 22.182f, -52,  14},  // WAG 橫瀾島
        };

        // Draw non-primary stations first so the user's nearest primary station renders on top
        for (int pass = 0; pass < 2; ++pass) {
            for (const auto& pin : kPins) {
                const bool is_home = (pin.idx == st_idx);
                if ((pass == 0 && is_home) || (pass == 1 && !is_home)) continue;

                int px = 0, py = 0;
                ProjectHkPoint(vp, pin.lon, pin.lat, &px, &py);
                const HkLiveTideReading& st = td.live_stations[pin.idx];
                const HkTideStationMeta& meta = GetHkTideStationMeta(pin.idx);

                char lbl[32];
                const char* tag_name = en ? meta.code : meta.tc_name;
                if (st.valid) {
                    std::snprintf(lbl, sizeof(lbl), "%s %.2f", tag_name, st.height_m);
                } else if (st.maintenance) {
                    std::snprintf(lbl, sizeof(lbl), en ? "%s Mnt" : "%s 維修", tag_name);
                } else {
                    std::snprintf(lbl, sizeof(lbl), "%s --", tag_name);
                }

                const int tw = c.MeasureText(fonts_.f12, lbl);
                const int bw = tw + 6;
                const int bh = 15;
                const int bx = std::clamp(px + pin.dx, kMapX + 4, kMapX + kMapW - bw - 4);
                const int by = std::clamp(py + pin.dy, kMapY + 22, kMapY + kMapH - 36);

                c.HaloLine(px, py, bx + bw / 2, by + bh / 2);
                c.FillCircle(px, py, 4, false);
                if (is_home) {
                    c.FillCircle(px, py, 3, true);
                } else {
                    c.Circle(px, py, 3, true);
                    c.FillCircle(px, py, 1, true);
                }

                if (is_home) {
                    c.FillRoundRect(bx - 1, by - 1, bw + 2, bh + 2, 3, false);
                    c.FillRoundRect(bx, by, bw, bh, 2, true);
                    c.DrawText(fonts_.f12, bx + 3, by + 1, lbl, false);
                } else {
                    c.FillRoundRect(bx, by, bw, bh, 2, false);
                    c.RoundRect(bx, by, bw, bh, 2, true);
                    c.DrawText(fonts_.f12, bx + 3, by + 1, lbl, true);
                }
            }
        }

        // Bottom map legend bar + accurate 10km scale bar
        c.HLine(kMapX, kMapY + kMapH - 18, kMapW, true);
        char leg[40];
        if (!td.live_update_time.empty()) {
            std::snprintf(leg, sizeof(leg),
                          en ? "Live %s · ■Home" : "實測 %s · ■主站",
                          td.live_update_time.c_str());
        } else {
            std::snprintf(leg, sizeof(leg), "%s",
                          en ? "HKO 5m Live · ■Home" : "天文台實測 · ■主站");
        }
        c.DrawTextTruncated(fonts_.f12, kMapX + 6, kMapY + kMapH - 15, 174, leg, true);
        hk_icons::DrawScaleBar(c, kMapX + kMapW - 76, kMapY + kMapH - 11, 42);
        c.DrawText(fonts_.f12, kMapX + kMapW - 31, kMapY + kMapH - 15, "10km", true);

        // --- Right Full-Height 7-Station Sidebar (x = 272..396, y = 27..278) ---
        constexpr int sx = 272;
        constexpr int sy = 27;
        constexpr int sw = 124;
        constexpr int sh = 251;
        c.RoundRect(sx, sy, sw, sh, 4, true);
        c.FillRect(sx + 1, sy + 1, sw - 2, 16, true);
        c.DrawTextCentered(fonts_.f12, sx + sw / 2, sy + 2,
                           en ? "7 HK Tide Gauges" : "全港七站潮位(m)", false);

        float min_v = 99.0f;
        float max_v = -99.0f;
        float max_scale = 3.0f;
        for (int i = 0; i < kHkTideStationCount; ++i) {
            if (td.live_stations[i].valid) {
                min_v = std::min(min_v, td.live_stations[i].height_m);
                max_v = std::max(max_v, td.live_stations[i].height_m);
                if (td.live_stations[i].height_m > max_scale - 0.3f) {
                    max_scale = std::ceil((td.live_stations[i].height_m + 0.4f) * 2.0f) * 0.5f;
                }
            }
        }

        constexpr int kRowY0 = sy + 19;
        constexpr int kRowH = 30;
        for (int i = 0; i < kHkTideStationCount; ++i) {
            const int ry = kRowY0 + i * kRowH;
            const bool is_home = (i == st_idx);
            const HkLiveTideReading& st = td.live_stations[i];
            const HkTideStationMeta& meta = GetHkTideStationMeta(i);

            if (i > 0 && !is_home && (i - 1) != st_idx) {
                c.DashedHLine(sx + 6, ry, sw - 12, 1, 3, true);
            }
            if (is_home) {
                c.FillRect(sx + 2, ry + 1, sw - 4, kRowH - 2, true);
            }
            const bool ink = !is_home;

            // Row line 1: Station name + live height
            if (en) {
                c.DrawTextTruncated(fonts_.f12, sx + 5, ry + 3, 82, meta.en_short, ink);
                if (st.valid) {
                    char vb[16];
                    std::snprintf(vb, sizeof(vb), "%.2fm", st.height_m);
                    c.DrawTextRight(fonts_.f12, sx + sw - 5, ry + 3, vb, ink);
                } else {
                    c.DrawTextRight(fonts_.f12, sx + sw - 5, ry + 3,
                                    st.maintenance ? "Maint." : "--", ink);
                }
            } else {
                c.DrawText(fonts_.f14, sx + 6, ry + 2, meta.tc_name, ink);
                if (st.valid) {
                    char vb[16];
                    std::snprintf(vb, sizeof(vb), "%.2fm", st.height_m);
                    c.DrawTextRight(fonts_.f14, sx + sw - 6, ry + 2, vb, ink);
                } else {
                    c.DrawTextRight(fonts_.f12, sx + sw - 6, ry + 4,
                                    st.maintenance ? "維修/暫停" : "--", ink);
                }
            }

            // Row line 2: Station 3-letter code + sleek 0..max_scale tide gauge slider
            c.DrawText(fonts_.f12, sx + 6, ry + 16, meta.code, ink);
            const int bx = sx + 38;
            const int bw = sw - 45;
            c.HLine(bx, ry + 22, bw, ink);
            for (int tick_m = 1; tick_m < static_cast<int>(max_scale); ++tick_m) {
                const int tx = bx + static_cast<int>(std::lround(
                                        (static_cast<float>(tick_m) / max_scale) * bw));
                c.VLine(tx, ry + 20, 5, ink);
            }
            if (st.valid) {
                const float f = std::clamp(st.height_m / max_scale, 0.0f, 1.0f);
                const int kx = bx + static_cast<int>(std::lround(f * (bw - 5)));
                c.FillRect(kx, ry + 19, 5, 7, ink);
            }
        }

        // Bottom full-HK live range footer
        c.HLine(sx, sy + sh - 19, sw, true);
        if (min_v <= max_v) {
            char fbuf[32];
            std::snprintf(fbuf, sizeof(fbuf),
                          en ? "HK %.2f–%.2fm" : "全港 %.2f–%.2fm", min_v, max_v);
            c.DrawTextCentered(fonts_.f12, sx + sw / 2, sy + sh - 15, fbuf, true);
        } else {
            c.DrawTextCentered(fonts_.f12, sx + sw / 2, sy + sh - 15,
                               en ? "HKO 5-min Live" : "每 5 分鐘更新", true);
        }

        DrawBottomNav(c, HkPage::kAstroTide, en ? "Wave" : "曲線", lang);
        return;
    }

    // ========================================================================
    // Mode 0 (Default): Sky-Meets-Sea Unified 24h Horizon Composition (方案 F)
    // Shared 00:00–24:00 Horizon Axis: Solar Arc ABOVE, Topographic Tide Wave BELOW!
    // ========================================================================
    constexpr int gx = 34;
    constexpr int gw = 354;
    constexpr int horizon_y = 148;
    auto map_x = [&](int min_of_day) -> int {
        const float t = std::clamp(static_cast<float>(min_of_day) / 1440.0f, 0.0f, 1.0f);
        return gx + static_cast<int>(std::lround(t * static_cast<float>(gw)));
    };

    float astro_now_m = 0.0f;
    int tide_trend = 0;
    const bool has_curve = (td.has_hhot || (td.has_hlt && td.extreme_count >= 2));
    const bool has_astro_now =
        has_curve && hk_weather::EvaluateAstroTideAtMinute(
                         td, has_now ? now_min : 12 * 60, &astro_now_m, &tide_trend);
    const HkLiveTideReading& live_st = td.live_stations[st_idx];

    const int rise_m = hk_weather::ParseHHMMMinutes(sun.sunrise_hhmm);
    const int set_m = hk_weather::ParseHHMMMinutes(sun.sunset_hhmm);
    const int noon_m = hk_weather::ParseHHMMMinutes(sun.transit_hhmm);
    const bool sun_valid = (rise_m >= 0 && set_m > rise_m);
    const int x_rise = map_x(sun_valid ? rise_m : 6 * 60 + 30);
    const int x_set = map_x(sun_valid ? set_m : 18 * 60);
    const int x_noon = map_x(noon_m >= 0 ? noon_m : (rise_m + set_m) / 2);
    const int x_now = has_now ? map_x(now_min) : -1;

    // === UPPER HALF: THE SKY (y = 26..148, AIRY WHITE PAPER) ===
    // 1. Top-left pure geometric Moonphase emblem + phase / tide regime / moon rise-set
    hk_icons::DrawMoonPhaseIcon(c, 34, 56, 22, moon.phase_01);
    const char* phase_name = hk_weather::MoonPhaseLabel(moon.phase_index, lang);
    const char* regime_short =
        en ? (moon.tide_regime == 2 ? "Spring" : (moon.tide_regime == 0 ? "Neap" : "Mod."))
           : hk_weather::TideRegimeLabel(moon.tide_regime, lang);
    c.DrawTextTruncated(fonts_.f14, 62, 36, 98, phase_name, true);
    char m_meta[40];
    std::snprintf(m_meta, sizeof(m_meta), "%d%% · %s", moon.illumination_pct, regime_short);
    c.DrawTextTruncated(fonts_.f12, 62, 54, 98, m_meta, true);

    char m_time[36];
    if (!moon.moonrise_hhmm.empty() && !moon.moonset_hhmm.empty()) {
        std::snprintf(m_time, sizeof(m_time),
                      en ? "↑%s ↓%s" : "月 %s/%s",
                      moon.moonrise_hhmm.c_str(), moon.moonset_hhmm.c_str());
    } else if (!moon.moonset_hhmm.empty()) {
        std::snprintf(m_time, sizeof(m_time),
                      en ? "Set %s" : "月落 %s", moon.moonset_hhmm.c_str());
    } else if (!moon.moonrise_hhmm.empty()) {
        std::snprintf(m_time, sizeof(m_time),
                      en ? "Rise %s" : "月出 %s", moon.moonrise_hhmm.c_str());
    } else {
        std::snprintf(m_time, sizeof(m_time),
                      en ? "Age %.1fd" : "月齡 %.1f天", moon.lunar_age_days);
    }
    c.DrawTextTruncated(fonts_.f12, 62, 69, 98, m_time, true);

    // 2. Top-right floating 42px Live Tide Hero Numeral + Trend Pill + Storm Surge Residual
    const bool show_live_h = live_st.valid;
    const bool show_any_h = show_live_h || has_astro_now;
    if (show_any_h) {
        const float h_val = show_live_h ? live_st.height_m : astro_now_m;
        char h_num[16];
        std::snprintf(h_num, sizeof(h_num), "%.2f", h_val);
        const int fnw = c.MeasureText(fonts_.num42, h_num);
        c.DrawText(fonts_.num42, 376 - fnw, 29, h_num, true);
        c.DrawText(fonts_.f14, 378, 52, "m", true);
    } else {
        const int fnw = c.MeasureText(fonts_.num42, "--");
        c.DrawText(fonts_.num42, 376 - fnw, 29, "--", true);
        c.DrawText(fonts_.f14, 378, 52, "m", true);
    }

    const char* trend_txt =
        has_astro_now
            ? (tide_trend >= 0 ? (en ? "▲RISING" : "▲漲潮中")
                               : (en ? "▼EBBING" : "▼退潮中"))
            : (en ? "24H TIDE" : "全日潮汐");
    const int tpw = std::max(54, c.MeasureText(fonts_.f12, trend_txt) + 10);
    if (!has_astro_now || tide_trend >= 0) {
        c.FillRoundRect(388 - tpw, 76, tpw, 15, 3, true);
        c.DrawTextCentered(fonts_.f12, 388 - tpw / 2, 77, trend_txt, false);
    } else {
        c.RoundRect(388 - tpw, 76, tpw, 15, 3, true);
        c.DrawTextCentered(fonts_.f12, 388 - tpw / 2, 77, trend_txt, true);
    }

    char surge_lbl[40];
    if (show_live_h && has_astro_now) {
        const float surge = live_st.height_m - astro_now_m;
        if (std::fabs(surge) >= 0.02f) {
            std::snprintf(surge_lbl, sizeof(surge_lbl),
                          en ? "Surge %+.2fm" : "潮差 %+.2fm", surge);
        } else {
            std::snprintf(surge_lbl, sizeof(surge_lbl),
                          en ? "Astro %.2fm" : "天文 %.2fm", astro_now_m);
        }
    } else if (has_astro_now) {
        std::snprintf(surge_lbl, sizeof(surge_lbl), "%s",
                      en ? "Astro Pred." : "天文預測");
    } else {
        std::snprintf(surge_lbl, sizeof(surge_lbl), "%s",
                      en ? "Syncing..." : "待同步");
    }
    c.DrawTextRight(fonts_.f12, 388, 94, surge_lbl, true);

    // 3. Full-width 24-Hour Solar Elevation Arc aligned directly on the shared 00:00–24:00 axis
    constexpr int sky_peak_h = 84;
    if (sun_valid) {
        int prev_sx = gx;
        int prev_sy = horizon_y;
        for (int dx = 0; dx <= gw; dx += 2) {
            const int minute = (dx * 1440) / gw;
            const int px = gx + dx;
            int py = horizon_y;
            if (minute >= rise_m && minute <= set_m) {
                const float u = static_cast<float>(minute - rise_m) /
                                static_cast<float>(set_m - rise_m);
                py = horizon_y - static_cast<int>(std::lround(
                                     std::sin(u * 3.14159265f) * static_cast<float>(sky_peak_h)));
                if (dx > 0 && prev_sy < horizon_y) {
                    const bool elapsed = (!has_now || minute <= now_min);
                    if (elapsed) {
                        c.Line(prev_sx, prev_sy, px, py, true);
                        c.Line(prev_sx, prev_sy - 1, px, py - 1, true);
                    } else if (((dx / 2) & 1) == 0) {
                        c.Line(prev_sx, prev_sy, px, py, true);
                    }
                }
            }
            prev_sx = px;
            prev_sy = py;
        }

        // Solar Noon zenith tick & peak altitude caption
        const int zenith_y = horizon_y - sky_peak_h;
        c.VLine(x_noon, zenith_y - 3, 6, true);
        char z_lbl[36];
        std::snprintf(z_lbl, sizeof(z_lbl),
                      en ? "Noon %s (%d°)" : "中天 %s (%d°)",
                      sun.transit_hhmm.c_str(),
                      static_cast<int>(std::lround(sun.max_altitude_deg)));
        c.DrawTextCentered(fonts_.f12, x_noon, zenith_y - 16, z_lbl, true);

        // Sunrise & Sunset pins anchored right on the horizon line
        c.FillCircle(x_rise, horizon_y, 3, true);
        c.FillCircle(x_set, horizon_y, 3, true);
        char r_lbl[24], s_lbl[24];
        std::snprintf(r_lbl, sizeof(r_lbl), en ? "Rise %s" : "日出 %s", sun.sunrise_hhmm.c_str());
        std::snprintf(s_lbl, sizeof(s_lbl), en ? "Set %s" : "日落 %s", sun.sunset_hhmm.c_str());
        const int rw = c.MeasureText(fonts_.f12, r_lbl);
        const int sw_txt = c.MeasureText(fonts_.f12, s_lbl);
        const int rtx = std::max(gx + 2, x_rise - 6 - rw);
        const int stx = std::min(gx + gw - sw_txt - 2, x_set + 6);
        c.DrawText(fonts_.f12, rtx, horizon_y - 14, r_lbl, true);
        c.DrawText(fonts_.f12, stx, horizon_y - 14, s_lbl, true);

        // Live Sunburst emblem on the solar curve during daytime + vertical NOW beam
        if (has_now && now_min >= rise_m && now_min <= set_m) {
            const float u_now = std::clamp(static_cast<float>(now_min - rise_m) /
                                               static_cast<float>(set_m - rise_m),
                                           0.0f, 1.0f);
            const int sun_now_y =
                horizon_y - static_cast<int>(std::lround(
                                std::sin(u_now * 3.14159265f) * static_cast<float>(sky_peak_h)));
            if (horizon_y - (sun_now_y + 7) > 2) {
                c.DashedVLine(x_now, sun_now_y + 7, horizon_y - (sun_now_y + 7), 2, 3, true);
            }
            // Crisp 8-ray sunburst marker
            c.FillCircle(x_now, sun_now_y, 7, false);
            c.Circle(x_now, sun_now_y, 5, true);
            c.FillCircle(x_now, sun_now_y, 3, true);
            for (int k = 0; k < 8; ++k) {
                const double ang = k * (3.14159265358979323846 / 4.0);
                const int rx0 = x_now + static_cast<int>(std::lround(std::cos(ang) * 7.0));
                const int ry0 = sun_now_y + static_cast<int>(std::lround(std::sin(ang) * 7.0));
                const int rx1 = x_now + static_cast<int>(std::lround(std::cos(ang) * 9.0));
                const int ry1 = sun_now_y + static_cast<int>(std::lround(std::sin(ang) * 9.0));
                c.Line(rx0, ry0, rx1, ry1, true);
            }
        } else if (has_now) {
            // Nighttime: crisp hollow-ring marker directly on the horizon at current HKT hour
            c.FillCircle(x_now, horizon_y, 5, false);
            c.Circle(x_now, horizon_y, 4, true);
            c.FillCircle(x_now, horizon_y, 2, true);
        }
    }

    // === SHARED HORIZON BAR (y = 148): UNIFIED 24-HOUR TIME AXIS ===
    c.HLine(gx, horizon_y, gw + 1, true);
    c.HLine(gx, horizon_y + 1, gw + 1, true);
    c.DrawTextRight(fonts_.f12, gx - 5, horizon_y - 6, en ? "Horz" : "地平", true);

    static constexpr const char* kHrs[5] = {"00:00", "06:00", "12:00", "18:00", "24:00"};
    for (int k = 0; k < 5; ++k) {
        const int tx = gx + (gw * k) / 4;
        c.VLine(tx, horizon_y - 2, 6, true);
        if (k == 0) {
            c.DrawText(fonts_.f12, tx, horizon_y + 4, kHrs[k], true);
        } else if (k == 4) {
            c.DrawTextRight(fonts_.f12, tx, horizon_y + 4, kHrs[k], true);
        } else {
            c.DrawTextCentered(fonts_.f12, tx, horizon_y + 4, kHrs[k], true);
        }
    }

    // === LOWER HALF: THE SEA (y = 178..270, EXACT SAME 00:00–24:00 AXIS) ===
    constexpr int kSeaY = 178;
    constexpr int kSeaH = 92;
    constexpr int kSeaBot = kSeaY + kSeaH;

    if (has_curve) {
        // Sample full 24h tide curve on heap (zero stack pressure on ESP32-S3)
        std::vector<float> curve_m(gw + 1, 1.2f);
        float dmin = 99.0f;
        float dmax = -99.0f;
        for (int dx = 0; dx <= gw; ++dx) {
            const int m = (dx * 1440 + gw / 2) / gw;
            float h = 1.2f;
            hk_weather::EvaluateAstroTideAtMinute(td, m, &h, nullptr);
            curve_m[dx] = h;
            dmin = std::min(dmin, h);
            dmax = std::max(dmax, h);
        }
        if (td.has_hlt) {
            for (int i = 0; i < td.extreme_count; ++i) {
                if (!td.extremes[i].valid) continue;
                dmin = std::min(dmin, td.extremes[i].height_m);
                dmax = std::max(dmax, td.extremes[i].height_m);
            }
        }
        float min_m = std::max(0.0f, std::floor((dmin - 0.20f) * 2.0f) * 0.5f);
        float max_m = std::ceil((dmax + 0.30f) * 2.0f) * 0.5f;
        if (max_m - min_m < 1.5f) max_m = min_m + 1.5f;
        const float span_m = std::max(0.5f, max_m - min_m);

        auto map_y = [&](float m) -> int {
            const float t = std::clamp((m - min_m) / span_m, 0.0f, 1.0f);
            return kSeaBot - static_cast<int>(std::lround(t * static_cast<float>(kSeaH)));
        };

        // Subtle mid-tide dashed guide & clean left Y-axis height ticks (in meters)
        const float mid_m = 0.5f * (min_m + max_m);
        const int y_mid = map_y(mid_m);
        c.DashedHLine(gx, y_mid, gw, 1, 6, true);

        char y0[12], y1[12], y2[12];
        std::snprintf(y0, sizeof(y0), "%.1f", max_m);
        std::snprintf(y1, sizeof(y1), "%.1f", mid_m);
        std::snprintf(y2, sizeof(y2), "%.1f", min_m);
        c.DrawTextRight(fonts_.f12, gx - 5, kSeaY - 4, y0, true);
        c.DrawTextRight(fonts_.f12, gx - 5, y_mid - 6, y1, true);
        c.DrawTextRight(fonts_.f12, gx - 5, kSeaBot - 9, y2, true);

        std::vector<int> cy(gw + 1, kSeaBot);
        for (int dx = 0; dx <= gw; ++dx) {
            cy[dx] = map_y(curve_m[dx]);
        }

        // 1. Delicate sparse micro-dot sea texture beneath the contour waves
        for (int dx = 0; dx <= gw; dx += 4) {
            const int px = gx + dx;
            const int top_y = cy[dx] + 14;
            for (int py = ((top_y + 3) / 4) * 4; py < kSeaBot - 1; py += 4) {
                if (((dx / 4 + py / 4) & 1) == 0) {
                    c.Pixel(px, py, true);
                }
            }
        }

        // 2. Two graceful parallel topographic sea-contour echo lines (+5px & +10px)
        for (int dx = 1; dx <= gw; ++dx) {
            const int x0 = gx + dx - 1;
            const int x1 = gx + dx;
            const int py0 = cy[dx - 1];
            const int py1 = cy[dx];
            if ((dx % 3) != 0 && py0 + 5 < kSeaBot && py1 + 5 < kSeaBot) {
                c.Line(x0, py0 + 5, x1, py1 + 5, true);
            }
            if ((dx % 6) < 3 && py0 + 10 < kSeaBot && py1 + 10 < kSeaBot) {
                c.Line(x0, py0 + 10, x1, py1 + 10, true);
            }
        }

        // 3. Razor-sharp 2px main sea-surface wave curve on top
        for (int dx = 1; dx <= gw; ++dx) {
            const int x0 = gx + dx - 1;
            const int x1 = gx + dx;
            c.Line(x0, cy[dx - 1], x1, cy[dx], true);
            c.Line(x0, cy[dx - 1] - 1, x1, cy[dx] - 1, true);
        }

        // Sea-floor baseline
        c.HLine(gx, kSeaBot, gw + 1, true);

        // 4. Continuous vertical NOW sky-to-sea beam + live bullseye bead on sea surface
        if (has_now) {
            // Avoid drawing vertical beam directly through the "00:00..24:00" horizon text band
            const int beam_y0 = kSeaY - 12;
            c.DashedVLine(x_now, beam_y0, kSeaBot - beam_y0, 2, 3, true);
            const int ny = cy[std::clamp(x_now - gx, 0, gw)];
            c.FillCircle(x_now, ny, 5, false);
            c.Circle(x_now, ny, 4, true);
            c.FillCircle(x_now, ny, 2, true);
        }

        // 5. High/Low extreme dots + non-overlapping editorial callout flags (next tide inverted!)
        if (td.has_hlt && td.extreme_count > 0) {
            int next_idx = -1;
            if (has_now) {
                for (int i = 0; i < td.extreme_count; ++i) {
                    if (td.extremes[i].valid && td.extremes[i].time_min >= now_min) {
                        next_idx = i;
                        break;
                    }
                }
            }

            struct FlagBox { int x0, y0, x1, y1; };
            std::vector<FlagBox> placed;
            for (int i = 0; i < td.extreme_count; ++i) {
                const auto& ex = td.extremes[i];
                if (!ex.valid) continue;
                const int ex_x = map_x(ex.time_min);
                const int ex_y = map_y(ex.height_m);
                const bool is_next = (i == next_idx);

                c.FillCircle(ex_x, ex_y, 4, false);
                if (ex.is_high) {
                    c.FillCircle(ex_x, ex_y, 3, true);
                } else {
                    c.Circle(ex_x, ex_y, 3, true);
                }

                char tag[32];
                std::snprintf(tag, sizeof(tag),
                              en ? "%s %s · %.2fm" : "%s %s · %.2fm",
                              ex.is_high ? (en ? "HI" : "高") : (en ? "LO" : "低"),
                              ex.time_hhmm.c_str(), ex.height_m);
                const int tw = c.MeasureText(fonts_.f12, tag);
                const int pad = is_next ? 4 : 3;
                const int fh = is_next ? 15 : 14;
                const int lx = std::clamp(ex_x - tw / 2, gx + 4, gx + gw - tw - 4);
                int ly = ex.is_high ? std::max(kSeaY - 14, ex_y - 22)
                                    : std::min(kSeaBot - 17, ex_y + 6);

                // Anti-overlap nudge if two flags collide horizontally & vertically
                for (const auto& pb : placed) {
                    const bool ov_x = (lx - pad < pb.x1 + 2) && (lx + tw + pad > pb.x0 - 2);
                    const bool ov_y = (ly - 1 < pb.y1 + 2) && (ly + fh > pb.y0 - 2);
                    if (ov_x && ov_y) {
                        ly = ex.is_high ? std::min(kSeaBot - fh - 2, ex_y + 8)
                                        : std::max(kSeaY - 12, ex_y - 20);
                    }
                }
                placed.push_back({lx - pad, ly - 1, lx + tw + pad, ly - 1 + fh});

                if (ex.is_high && ex_y - (ly + fh - 1) >= 2) {
                    c.VLine(ex_x, ly + fh - 1, ex_y - (ly + fh - 1) - 3, true);
                }
                if (is_next) {
                    c.FillRoundRect(lx - pad, ly - 1, tw + pad * 2, fh, 3, true);
                    c.DrawText(fonts_.f12, lx, ly + 1, tag, false);
                } else {
                    c.FillRoundRect(lx - pad, ly - 1, tw + pad * 2, fh, 2, false);
                    c.RoundRect(lx - pad, ly - 1, tw + pad * 2, fh, 2, true);
                    c.DrawText(fonts_.f12, lx, ly, tag, true);
                }
            }
        }
    } else {
        c.DrawTextCentered(fonts_.f14, 200, 214,
                           en ? "Tide curve loads on next HKO sync"
                              : "下次與香港天文台同步後顯示全日潮汐曲線",
                           true);
        c.DrawTextCentered(fonts_.f12, 200, 236,
                           en ? "Press OK on Page 1 to sync now"
                              : "返回第①頁按 OK 可立即同步",
                           true);
    }

    DrawBottomNav(c, HkPage::kAstroTide, en ? "Map" : "七站圖", lang);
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
        en ? "①Local → ②9D → ③Map → ④Storm → ⑤Track → ⑥Tide"
           : "①本區 → ②九天 → ③實時地圖 → ④雷暴 → ⑤風暴圖 → ⑥天文潮",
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
