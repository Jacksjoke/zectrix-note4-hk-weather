#include "hk_icons.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hk_icons {

namespace {

void DrawSun(HkCanvas& c, int cx, int cy, int r, int ray_len, bool filled) {
    if (filled) {
        c.FillCircle(cx, cy, r, true);
    } else {
        c.FillCircle(cx, cy, r, false);
        c.Circle(cx, cy, r, true);
        if (r >= 6) c.Circle(cx, cy, r - 1, true);
    }
    const int inner = r + 2;
    const int outer = inner + ray_len;
    const int diag_outer = inner + std::max(2, ray_len * 82 / 100);
    const int diag_in = static_cast<int>(std::round(inner * 0.707f));
    const int diag_out = static_cast<int>(std::round(diag_outer * 0.707f));
    const int thick = r >= 8 ? 2 : 1;

    c.ThickLine(cx, cy - inner, cx, cy - outer, thick, true);
    c.ThickLine(cx, cy + inner, cx, cy + outer, thick, true);
    c.ThickLine(cx - inner, cy, cx - outer, cy, thick, true);
    c.ThickLine(cx + inner, cy, cx + outer, cy, thick, true);
    c.ThickLine(cx - diag_in, cy - diag_in, cx - diag_out, cy - diag_out, 1, true);
    c.ThickLine(cx + diag_in, cy - diag_in, cx + diag_out, cy - diag_out, 1, true);
    c.ThickLine(cx - diag_in, cy + diag_in, cx - diag_out, cy + diag_out, 1, true);
    c.ThickLine(cx + diag_in, cy + diag_in, cx + diag_out, cy + diag_out, 1, true);
}

void DrawCloud(HkCanvas& c, int cx, int cy, int w, int h, bool shaded) {
    // Cloud silhouette built from 3 overlapping circles + flat rounded base.
    const int r_left = std::max(3, h * 34 / 100);
    const int r_mid = std::max(4, h * 47 / 100);
    const int r_right = std::max(3, h * 36 / 100);
    const int base_y = cy + h / 2 - 1;
    const int x_left = cx - w / 4;
    const int x_mid = cx - w / 22;
    const int x_right = cx + w / 4;
    const int y_left = base_y - r_left;
    const int y_mid = base_y - r_mid - h / 10;
    const int y_right = base_y - r_right;

    // Outer black silhouette
    c.FillCircle(x_left, y_left, r_left + 1, true);
    c.FillCircle(x_mid, y_mid, r_mid + 1, true);
    c.FillCircle(x_right, y_right, r_right + 1, true);
    c.FillRect(x_left, base_y - r_left - 1, x_right - x_left, r_left + 3, true);

    // Interior fill (crisp 2px wall on large hero icons, 1px on compact icons)
    const int inset = w >= 34 ? 2 : 1;
    const int il = std::max(1, r_left - inset + 1);
    const int im = std::max(2, r_mid - inset + 1);
    const int ir = std::max(1, r_right - inset + 1);

    c.FillCircle(x_left, y_left, il, false);
    c.FillCircle(x_mid, y_mid, im, false);
    c.FillCircle(x_right, y_right, ir, false);
    c.FillRect(x_left, base_y - il, x_right - x_left, il + 1 - (inset - 1), false);

    if (shaded) {
        // Graphic 45-degree meteorological storm-cloud hatching strictly clipped inside cloud interior
        const int x0 = x_left - il;
        const int x1 = x_right + ir;
        const int y0 = y_mid - im;
        const int y1 = base_y - (inset - 1);
        const int belly_y = base_y - std::max(3, h / 4);
        const int il2 = (il - 1) * (il - 1);
        const int im2 = (im - 1) * (im - 1);
        const int ir2 = (ir - 1) * (ir - 1);
        for (int py = y0; py <= y1; ++py) {
            for (int px = x0; px <= x1; ++px) {
                const int dl = (px - x_left) * (px - x_left) + (py - y_left) * (py - y_left);
                const int dm = (px - x_mid) * (px - x_mid) + (py - y_mid) * (py - y_mid);
                const int dr = (px - x_right) * (px - x_right) + (py - y_right) * (py - y_right);
                const bool in_rect = (px >= x_left && px <= x_right &&
                                      py >= base_y - il + 1 && py <= y1 - 1);
                if (!(dl <= il2 || dm <= im2 || dr <= ir2 || in_rect)) continue;
                if (!c.IsBlack(px, py)) {
                    const bool in_belly = (py >= belly_y);
                    const bool hatch = in_belly ? (((px + py) % 3) == 0)
                                                : (((px + py) % 5) == 0);
                    if (hatch) {
                        c.Pixel(px, py, true);
                    }
                }
            }
        }
    } else if (w >= 34) {
        // Subtle crisp shadow highlight along lower-right belly for graphic depth
        const int shadow_y = base_y - 3;
        c.DashedHLine(x_left + 2, shadow_y, x_right - x_left - 2, 1, 2, true);
    }
}

void DrawRainStreaks(HkCanvas& c, int cx, int top_y, int span_w, int len,
                     int count, int thickness) {
    if (count <= 0) return;
    const int start_x = cx - span_w / 2;
    const int step = count > 1 ? span_w / (count - 1) : 0;
    for (int i = 0; i < count; ++i) {
        const int x0 = start_x + i * step;
        const int y0 = top_y + (i & 1) * std::max(1, len / 4);
        c.ThickLine(x0, y0, x0 - len / 3, y0 + len, thickness, true);
    }
}

void DrawCrescentMoon(HkCanvas& c, int cx, int cy, int r) {
    c.FillCircle(cx, cy, r, true);
    c.FillCircle(cx + r * 42 / 100, cy - r * 22 / 100, r * 82 / 100, false);
    // Tiny decorative stars
    const int sx = cx + r * 65 / 100;
    const int sy = cy - r * 55 / 100;
    c.HLine(sx - 2, sy, 5, true);
    c.VLine(sx, sy - 2, 5, true);
}

void DrawThermometer(HkCanvas& c, int cx, int cy, int size, bool hot) {
    const int bulb_r = std::max(3, size / 7);
    const int stem_w = std::max(4, size / 7);
    const int top_y = cy - size * 36 / 100;
    const int bulb_y = cy + size * 24 / 100;
    c.RoundRect(cx - stem_w / 2, top_y, stem_w, bulb_y - top_y, stem_w / 2, true);
    c.FillCircle(cx, bulb_y, bulb_r, true);
    const int fill_top = hot ? (top_y + size / 6) : (bulb_y - size / 5);
    c.FillRect(cx - std::max(1, stem_w / 4), fill_top, std::max(2, stem_w / 2),
               bulb_y - fill_top, true);
    // Scale ticks
    for (int i = 0; i < 3; ++i) {
        c.HLine(cx + stem_w / 2 + 2, top_y + 4 + i * std::max(3, size / 8), 3, true);
    }
}

}  // namespace

const char* HkoIconLabel(int code, HkLanguage lang) {
    if (lang == HkLanguage::kEn) {
        switch (code) {
            case 50: return "Sunny";
            case 51: return "Sunny Periods";
            case 52: return "Sunny Intervals";
            case 53: return "Sunny & Showers";
            case 54: return "Sunny & Rain";
            case 60: return "Cloudy";
            case 61: return "Overcast";
            case 62: return "Light Rain";
            case 63: return "Rain";
            case 64: return "Heavy Rain";
            case 65: return "Thunderstorms";
            case 70:
            case 71:
            case 72:
            case 73:
            case 74:
            case 75: return "Fine Night";
            case 76: return "Mainly Cloudy";
            case 77: return "Mainly Fine";
            case 80: return "Windy";
            case 81: return "Dry";
            case 82: return "Humid";
            case 83: return "Fog";
            case 84: return "Mist";
            case 85: return "Haze";
            case 90: return "Hot";
            case 91: return "Warm";
            case 92: return "Cool";
            case 93: return "Cold";
            default: return "HK Weather";
        }
    }
    switch (code) {
        case 50: return "天晴";
        case 51: return "部分有陽光";
        case 52: return "短暫有陽光";
        case 53: return "陽光幾陣雨";
        case 54: return "陽光有驟雨";
        case 60: return "多雲";
        case 61: return "密雲";
        case 62: return "微雨";
        case 63: return "有雨";
        case 64: return "大雨";
        case 65: return "雷暴";
        case 70:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75: return "天色良好";
        case 76: return "大致多雲";
        case 77: return "大致天晴";
        case 80: return "大風";
        case 81: return "乾燥";
        case 82: return "潮濕";
        case 83: return "有霧";
        case 84: return "薄霧";
        case 85: return "煙霞";
        case 90: return "酷熱";
        case 91: return "溫暖";
        case 92: return "清涼";
        case 93: return "寒冷";
        default: return "香港天氣";
    }
}

void DrawLightningBolt(HkCanvas& c, int cx, int cy, int size, bool black) {
    const int h = std::max(8, size);
    const int w = std::max(5, size * 60 / 100);
    const HkPoint pts[6] = {
        {cx + w / 6, cy - h / 2},
        {cx - w / 2, cy + h / 12},
        {cx + w / 10, cy + h / 12},
        {cx - w / 6, cy + h / 2},
        {cx + w / 2, cy - h / 10},
        {cx - w / 10, cy - h / 10},
    };
    c.FillPolygon(pts, 6, black);
}

void DrawRaindrop(HkCanvas& c, int cx, int cy, int r, bool filled, bool black) {
    const int rad = std::max(2, r);
    const int tip_y = cy - rad - rad / 2;
    const int bot_y = cy + rad / 2;
    if (filled) {
        c.FillCircle(cx, bot_y, rad, black);
        const HkPoint tri[3] = {
            {cx, tip_y},
            {cx - rad, bot_y},
            {cx + rad, bot_y},
        };
        c.FillPolygon(tri, 3, black);
    } else {
        c.Circle(cx, bot_y, rad, black);
        c.Line(cx, tip_y, cx - rad, bot_y, black);
        c.Line(cx, tip_y, cx + rad, bot_y, black);
    }
}

void DrawWarningTriangle(HkCanvas& c, int cx, int cy, int size, bool black) {
    const int half_h = std::max(4, size / 2);
    const int half_w = std::max(5, size * 56 / 100);
    const HkPoint pts[3] = {
        {cx, cy - half_h},
        {cx - half_w, cy + half_h},
        {cx + half_w, cy + half_h},
    };
    c.DrawPolyline(pts, 3, true, black);
    // Exclamation mark inside
    c.VLine(cx, cy - half_h / 3, std::max(2, half_h - 1), black);
    c.Pixel(cx, cy + half_h - 2, black);
}

void DrawWeatherIcon(HkCanvas& c, int x, int y, int size, int hko_code) {
    const int cx = x + size / 2;
    const int cy = y + size / 2;
    const int thick = size >= 44 ? 2 : 1;

    switch (hko_code) {
        case 50: {  // Sunny
            DrawSun(c, cx, cy, size * 20 / 100, size * 18 / 100, false);
            break;
        }
        case 51:
        case 52: {  // Sunny periods / intervals
            DrawSun(c, cx - size * 16 / 100, cy - size * 14 / 100,
                    std::max(3, size * 14 / 100), std::max(2, size * 12 / 100), false);
            DrawCloud(c, cx + size * 8 / 100, cy + size * 10 / 100,
                      size * 68 / 100, size * 46 / 100, false);
            break;
        }
        case 53:
        case 54: {  // Sunny with showers
            DrawSun(c, cx - size * 18 / 100, cy - size * 20 / 100,
                    std::max(3, size * 12 / 100), std::max(2, size * 10 / 100), false);
            DrawCloud(c, cx + size * 6 / 100, cy - size * 2 / 100,
                      size * 68 / 100, size * 42 / 100, false);
            DrawRainStreaks(c, cx + size * 4 / 100, cy + size * 24 / 100,
                            size * 42 / 100, std::max(5, size * 18 / 100), 3, thick);
            break;
        }
        case 60: {  // Cloudy
            DrawCloud(c, cx, cy + size * 4 / 100, size * 80 / 100, size * 52 / 100, false);
            break;
        }
        case 61: {  // Overcast
            DrawCloud(c, cx - size * 10 / 100, cy - size * 10 / 100,
                      size * 64 / 100, size * 42 / 100, true);
            DrawCloud(c, cx + size * 6 / 100, cy + size * 10 / 100,
                      size * 72 / 100, size * 46 / 100, false);
            break;
        }
        case 62: {  // Light rain
            DrawCloud(c, cx, cy - size * 10 / 100, size * 76 / 100, size * 46 / 100, false);
            DrawRainStreaks(c, cx, cy + size * 20 / 100,
                            size * 34 / 100, std::max(5, size * 18 / 100), 2, thick);
            break;
        }
        case 63: {  // Rain
            DrawCloud(c, cx, cy - size * 12 / 100, size * 78 / 100, size * 46 / 100, false);
            DrawRainStreaks(c, cx, cy + size * 18 / 100,
                            size * 48 / 100, std::max(6, size * 22 / 100), 3, thick);
            break;
        }
        case 64: {  // Heavy rain
            DrawCloud(c, cx, cy - size * 14 / 100, size * 80 / 100, size * 46 / 100, true);
            DrawRainStreaks(c, cx, cy + size * 16 / 100,
                            size * 56 / 100, std::max(7, size * 24 / 100), 4, thick);
            break;
        }
        case 65: {  // Thunderstorms
            DrawCloud(c, cx, cy - size * 14 / 100, size * 80 / 100, size * 44 / 100, true);
            DrawLightningBolt(c, cx, cy + size * 24 / 100, std::max(10, size * 42 / 100), true);
            if (size >= 40) {
                DrawRainStreaks(c, cx - size * 24 / 100, cy + size * 20 / 100, 6, 8, 1, 1);
                DrawRainStreaks(c, cx + size * 24 / 100, cy + size * 20 / 100, 6, 8, 1, 1);
            }
            break;
        }
        case 70:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75:
        case 77: {  // Fine night
            DrawCrescentMoon(c, cx - size * 4 / 100, cy, std::max(6, size * 28 / 100));
            break;
        }
        case 76: {  // Mainly cloudy night
            DrawCrescentMoon(c, cx - size * 16 / 100, cy - size * 14 / 100,
                             std::max(4, size * 18 / 100));
            DrawCloud(c, cx + size * 8 / 100, cy + size * 10 / 100,
                      size * 68 / 100, size * 44 / 100, false);
            break;
        }
        case 80: {  // Windy
            for (int i = -1; i <= 1; ++i) {
                const int ly = cy + i * std::max(5, size * 18 / 100);
                const int lw = size * (i == 0 ? 68 : 54) / 100;
                const int lx = cx - lw / 2;
                c.ThickLine(lx, ly, lx + lw, ly, thick, true);
                c.Circle(lx + lw, ly - (i <= 0 ? 3 : -3), 3, true);
            }
            break;
        }
        case 81: {  // Dry
            DrawSun(c, cx, cy - size * 4 / 100, size * 18 / 100, size * 14 / 100, false);
            c.DashedHLine(cx - size * 30 / 100, cy + size * 34 / 100, size * 60 / 100, 3, 2, true);
            break;
        }
        case 82: {  // Humid
            DrawRaindrop(c, cx, cy - size * 8 / 100, std::max(3, size * 12 / 100), false, true);
            DrawRaindrop(c, cx - size * 18 / 100, cy + size * 14 / 100,
                         std::max(2, size * 9 / 100), true, true);
            DrawRaindrop(c, cx + size * 18 / 100, cy + size * 14 / 100,
                         std::max(2, size * 9 / 100), true, true);
            break;
        }
        case 83:
        case 84:
        case 85: {  // Fog / Mist / Haze
            DrawCloud(c, cx, cy - size * 14 / 100, size * 74 / 100, size * 42 / 100, false);
            const int bw = size * 68 / 100;
            for (int i = 0; i < 3; ++i) {
                const int ly = cy + size * 16 / 100 + i * std::max(4, size * 11 / 100);
                c.DashedHLine(cx - bw / 2 + (i & 1) * 4, ly, bw - (i & 1) * 8, 6, 2, true);
            }
            break;
        }
        case 90:
        case 91: {  // Hot / Warm
            DrawThermometer(c, cx - size * 12 / 100, cy, size, true);
            DrawSun(c, cx + size * 20 / 100, cy - size * 12 / 100,
                    std::max(2, size * 9 / 100), std::max(2, size * 8 / 100), true);
            break;
        }
        case 92:
        case 93: {  // Cool / Cold
            DrawThermometer(c, cx - size * 12 / 100, cy, size, false);
            const int sx = cx + size * 20 / 100;
            const int sy = cy;
            const int sr = std::max(4, size * 14 / 100);
            c.Line(sx - sr, sy, sx + sr, sy, true);
            c.Line(sx, sy - sr, sx, sy + sr, true);
            c.Line(sx - sr * 7 / 10, sy - sr * 7 / 10, sx + sr * 7 / 10, sy + sr * 7 / 10, true);
            c.Line(sx + sr * 7 / 10, sy - sr * 7 / 10, sx - sr * 7 / 10, sy + sr * 7 / 10, true);
            break;
        }
        default: {
            DrawCloud(c, cx, cy, size * 76 / 100, size * 48 / 100, false);
            break;
        }
    }
}

void DrawWifiIcon(HkCanvas& c, int x, int y, bool connected, int rssi, bool black) {
    // 14x11 crisp solid-arc Wi-Fi icon
    const int cx = x + 7;
    const int by = y + 10;
    if (!connected) {
        c.FillCircle(cx, by - 1, 1, black);
        c.Line(x + 2, y + 1, x + 12, y + 10, black);
        c.Line(x + 12, y + 1, x + 2, y + 10, black);
        return;
    }
    c.FillCircle(cx, by - 1, 1, black);
    const int bars = (rssi >= -60) ? 3 : (rssi >= -75 ? 2 : 1);
    for (int b = 1; b <= bars; ++b) {
        const float r = static_cast<float>(b * 3);
        const int steps = b * 12;
        for (int s = 0; s <= steps; ++s) {
            // Sweep -48 deg to +48 deg around straight-up
            const float ang = (-0.84f + 1.68f * static_cast<float>(s) / static_cast<float>(steps));
            const int px = cx + static_cast<int>(std::lround(r * std::sin(ang)));
            const int py = (by - 1) - static_cast<int>(std::lround(r * std::cos(ang)));
            c.Pixel(px, py, black);
        }
    }
}

void DrawCompassRose(HkCanvas& c, int cx, int cy) {
    // Crisp 15x17 cartographic North arrow + tiny geometric 'N'
    c.FillRect(cx - 5, cy - 10, 11, 19, false);
    // Tiny 'N' (5x5) at top
    const int ny = cy - 9;
    c.VLine(cx - 2, ny, 5, true);
    c.VLine(cx + 2, ny, 5, true);
    c.Line(cx - 2, ny, cx + 2, ny + 4, true);
    // Split North pointer diamond: left half solid black, right half white outline
    const HkPoint left_half[3] = {{cx, cy - 3}, {cx - 3, cy + 6}, {cx, cy + 4}};
    c.FillPolygon(left_half, 3, true);
    c.Line(cx, cy - 3, cx + 3, cy + 6, true);
    c.Line(cx + 3, cy + 6, cx, cy + 4, true);
    c.Line(cx, cy - 3, cx, cy + 4, true);
}

void DrawScaleBar(HkCanvas& c, int x, int y, int px_len) {
    // Alternating cartographic scale bar (px_len split into 2 halves = 0..5..10km)
    const int len = std::max(16, px_len);
    const int half = len / 2;
    c.FillRect(x - 1, y - 1, len + 3, 5, false);
    c.Rect(x, y, len, 3, true);
    c.FillRect(x, y, half, 3, true);
    c.VLine(x, y - 2, 5, true);
    c.VLine(x + half, y - 1, 4, true);
    c.VLine(x + len - 1, y - 2, 5, true);
}

void DrawMetricIcon(HkCanvas& c, int x, int y, int kind, bool black) {
    const int cx = x + 4;
    const int cy = y + 5;
    if (kind == 0) {
        // Humidity droplet (9x10)
        DrawRaindrop(c, cx, cy, 3, false, black);
        c.Pixel(cx + 1, cy + 2, black);
    } else if (kind == 1) {
        // Rainfall streaks under mini cloud arc
        c.HLine(x + 1, y + 3, 7, black);
        c.HLine(x + 2, y + 2, 5, black);
        c.Line(x + 2, y + 5, x + 1, y + 9, black);
        c.Line(x + 5, y + 5, x + 4, y + 9, black);
        c.Line(x + 8, y + 5, x + 7, y + 9, black);
    } else {
        // UV sun glyph
        c.Circle(cx, cy, 2, black);
        c.Pixel(cx, cy - 4, black);
        c.Pixel(cx, cy + 4, black);
        c.Pixel(cx - 4, cy, black);
        c.Pixel(cx + 4, cy, black);
        c.Pixel(cx - 3, cy - 3, black);
        c.Pixel(cx + 3, cy - 3, black);
        c.Pixel(cx - 3, cy + 3, black);
        c.Pixel(cx + 3, cy + 3, black);
    }
}

void DrawPsrBars(HkCanvas& c, int x, int y, int level, bool black) {
    // 4 rising bars inside 13x9 px box (clear visual step even at level 1)
    const int lvl = std::clamp(level, 0, 4);
    static constexpr int kHeights[4] = {4, 5, 7, 9};
    for (int i = 0; i < 4; ++i) {
        const int bh = kHeights[i];
        const int bx = x + i * 3;
        const int by = y + (9 - bh);
        if (i < lvl) {
            c.FillRect(bx, by, 2, bh, black);
        } else {
            // Subtle 1px baseline dot for inactive bars
            c.FillRect(bx, y + 8, 2, 1, black);
        }
    }
}

void DrawMiniAlertIcon(HkCanvas& c, int x, int y, int kind, bool black) {
    const int cx = x + 5;
    const int cy = y + 5;
    if (kind == 0) {
        // Rainstorm cloud + 3 drops
        c.FillCircle(cx - 2, y + 4, 2, black);
        c.FillCircle(cx, y + 3, 2, black);
        c.FillCircle(cx + 2, y + 4, 2, black);
        c.HLine(cx - 2, y + 5, 5, black);
        c.Line(cx - 2, y + 7, cx - 3, y + 10, black);
        c.Line(cx, y + 7, cx - 1, y + 10, black);
        c.Line(cx + 2, y + 7, cx + 1, y + 10, black);
    } else if (kind == 1) {
        // Lightning bolt
        DrawLightningBolt(c, cx, cy, 10, black);
    } else if (kind == 2) {
        // Flood house + wave
        const HkPoint roof[3] = {{cx, y + 1}, {cx - 4, y + 4}, {cx + 4, y + 4}};
        c.FillPolygon(roof, 3, black);
        c.FillRect(cx - 2, y + 4, 5, 3, black);
        for (int px = x; px <= x + 10; ++px) {
            c.Pixel(px, y + 9 + (((px - x) / 2) & 1), black);
        }
    } else {
        // Heavy rain droplets
        DrawRaindrop(c, cx - 2, y + 4, 2, true, black);
        DrawRaindrop(c, cx + 2, y + 7, 2, true, black);
    }
}

void DrawSettingsIcon(HkCanvas& c, int x, int y, int kind, bool black) {
    const int cx = x + 6;
    const int cy = y + 6;
    switch (kind) {
        case 0: {  // Map pin (District)
            c.Circle(cx, y + 5, 4, black);
            c.FillCircle(cx, y + 5, 1, black);
            c.Line(cx - 3, y + 8, cx, y + 13, black);
            c.Line(cx + 3, y + 8, cx, y + 13, black);
            break;
        }
        case 1: {  // Clock (Refresh interval)
            c.Circle(cx, cy, 6, black);
            c.VLine(cx, cy - 4, 4, black);
            c.HLine(cx, cy, 4, black);
            break;
        }
        case 2: {  // Auto-cycle arrows
            c.RoundRect(x + 1, y + 2, 11, 9, 3, black);
            c.FillRect(x + 5, y + 1, 3, 2, !black);
            c.FillRect(x + 5, y + 10, 3, 2, !black);
            // Tiny arrowheads top-right and bottom-left
            c.Pixel(x + 9, y + 1, black);
            c.Pixel(x + 9, y + 3, black);
            c.Pixel(x + 10, y + 2, black);
            c.Pixel(x + 3, y + 9, black);
            c.Pixel(x + 3, y + 11, black);
            c.Pixel(x + 2, y + 10, black);
            break;
        }
        case 3: {  // Warning triangle (HKO Alert Auto-Jump)
            DrawWarningTriangle(c, cx, cy, 11, black);
            break;
        }
        case 4: {  // Sync cloud + arrow
            c.Circle(cx - 2, y + 5, 2, black);
            c.Circle(cx + 1, y + 4, 3, black);
            c.Circle(cx + 4, y + 6, 2, black);
            c.HLine(cx - 2, y + 7, 7, black);
            c.VLine(cx, y + 8, 5, black);
            c.Line(cx - 2, y + 10, cx, y + 12, black);
            c.Line(cx + 2, y + 10, cx, y + 12, black);
            break;
        }
        case 6: {  // Globe (Language TC / EN)
            c.Circle(cx, cy, 6, black);
            c.HLine(cx - 5, cy, 11, black);
            c.HLine(cx - 4, cy - 3, 9, black);
            c.HLine(cx - 4, cy + 3, 9, black);
            c.VLine(cx, cy - 5, 11, black);
            c.Line(cx - 2, cy - 5, cx - 3, cy, black);
            c.Line(cx - 3, cy, cx - 2, cy + 5, black);
            c.Line(cx + 2, cy - 5, cx + 3, cy, black);
            c.Line(cx + 3, cy, cx + 2, cy + 5, black);
            break;
        }
        case 5:
        default: {  // Mini QR code glyph (Wi-Fi QR Setup)
            c.Rect(x + 1, y + 1, 5, 5, black);
            c.Pixel(x + 3, y + 3, black);
            c.Rect(x + 8, y + 1, 5, 5, black);
            c.Pixel(x + 10, y + 3, black);
            c.Rect(x + 1, y + 8, 5, 5, black);
            c.Pixel(x + 3, y + 10, black);
            c.FillRect(x + 8, y + 8, 2, 2, black);
            c.FillRect(x + 11, y + 11, 2, 2, black);
            c.Pixel(x + 11, y + 8, black);
            c.Pixel(x + 8, y + 11, black);
            break;
        }
    }
}

void DrawShieldCheck(HkCanvas& c, int x, int y, bool black) {
    // 11x12 shield outline with checkmark inside
    c.HLine(x + 1, y, 9, black);
    c.VLine(x, y + 1, 5, black);
    c.VLine(x + 10, y + 1, 5, black);
    c.Line(x, y + 6, x + 5, y + 11, black);
    c.Line(x + 10, y + 6, x + 5, y + 11, black);
    c.Line(x + 3, y + 5, x + 5, y + 7, black);
    c.Line(x + 5, y + 7, x + 8, y + 3, black);
}

void DrawPowerIcon(HkCanvas& c, int cx, int cy, int r, bool black) {
    c.Circle(cx, cy, r, black);
    c.Circle(cx, cy, r - 1, black);
    // Top gap + vertical stem
    c.FillRect(cx - 3, cy - r - 1, 7, 5, !black);
    c.FillRect(cx - 1, cy - r - 2, 3, r + 1, black);
}

void DrawHkSkyline(HkCanvas& c, int x, int y, int w, int h, bool black) {
    // Minimalist Victoria Harbour skyline silhouette (IFC2, Bank of China Tower,
    // Central Plaza, Convention Centre wave roof, Victoria Peak contour, harbour waves)
    const int base_y = y + h - 10;

    // Gentle Victoria Peak backdrop ridge (dotted contour)
    const HkPoint peak[6] = {
        {x, base_y - 6},
        {x + w * 18 / 100, base_y - h * 58 / 100},
        {x + w * 40 / 100, base_y - h * 72 / 100},
        {x + w * 64 / 100, base_y - h * 54 / 100},
        {x + w * 84 / 100, base_y - h * 42 / 100},
        {x + w, base_y - 10},
    };
    c.DrawPolyline(peak, 6, false, black);

    // Mid-rise blocks left
    c.FillRect(x + 12, base_y - 18, 12, 18, black);
    c.FillRect(x + 28, base_y - 26, 14, 26, black);
    c.FillRect(x + 48, base_y - 20, 11, 20, black);

    // Iconic IFC Two (tall tapered crown tower)
    const int ifc_x = x + w * 24 / 100;
    c.FillRect(ifc_x, base_y - h + 16, 16, h - 16, black);
    c.FillRect(ifc_x + 2, base_y - h + 12, 12, 4, black);
    c.VLine(ifc_x + 3, base_y - h + 9, 3, black);
    c.VLine(ifc_x + 12, base_y - h + 9, 3, black);
    // Subtle vertical white window lines on IFC
    c.DashedVLine(ifc_x + 5, base_y - h + 20, h - 24, 2, 2, !black);
    c.DashedVLine(ifc_x + 10, base_y - h + 20, h - 24, 2, 2, !black);

    // Mid-rise filler
    c.FillRect(ifc_x + 22, base_y - 30, 14, 30, black);
    c.FillRect(ifc_x + 40, base_y - 22, 16, 22, black);

    // Iconic Bank of China Tower (geometric diagonal prisms + twin spires)
    const int boc_x = x + w * 50 / 100;
    const int boc_h = h - 18;
    c.FillRect(boc_x, base_y - boc_h, 18, boc_h, black);
    c.VLine(boc_x + 4, base_y - boc_h - 10, 10, black);
    c.VLine(boc_x + 13, base_y - boc_h - 8, 8, black);
    // White geometric X-bracing signature of I.M. Pei's Bank of China Tower
    c.Line(boc_x + 1, base_y - boc_h + 4, boc_x + 16, base_y - boc_h + 19, !black);
    c.Line(boc_x + 16, base_y - boc_h + 4, boc_x + 1, base_y - boc_h + 19, !black);
    c.Line(boc_x + 1, base_y - boc_h + 20, boc_x + 16, base_y - boc_h + 35, !black);
    c.Line(boc_x + 16, base_y - boc_h + 20, boc_x + 1, base_y - boc_h + 35, !black);

    // Central Plaza (stepped pyramid spire)
    const int cp_x = x + w * 68 / 100;
    c.FillRect(cp_x, base_y - h + 22, 14, h - 22, black);
    const HkPoint spire[3] = {
        {cp_x + 7, base_y - h + 10},
        {cp_x + 1, base_y - h + 22},
        {cp_x + 13, base_y - h + 22},
    };
    c.FillPolygon(spire, 3, black);
    c.VLine(cp_x + 7, base_y - h + 4, 6, black);

    // HKCEC swooping roof + right skyline
    const int cc_x = x + w * 79 / 100;
    c.FillRect(cc_x, base_y - 16, 28, 16, black);
    c.Line(cc_x - 2, base_y - 16, cc_x + 14, base_y - 23, black);
    c.Line(cc_x + 14, base_y - 23, cc_x + 30, base_y - 16, black);
    c.FillRect(x + w - 26, base_y - 24, 14, 24, black);

    // Victoria Harbour waterline + gentle reflection ripples
    c.HLine(x, base_y, w, black);
    c.DashedHLine(x + 10, base_y + 3, w - 20, 8, 5, black);
    c.DashedHLine(x + 28, base_y + 6, w - 56, 5, 7, black);
}

void DrawSunHorizonIcon(HkCanvas& c, int x, int y, bool rising, bool black) {
    // 22x18 px crisp vector sunrise/sunset emblem
    const int cx = x + 11;
    const int hy = y + 14;

    // Direction arrow at very top (up arrow for sunrise, down arrow for sunset)
    if (rising) {
        c.Line(cx, y + 1, cx - 3, y + 4, black);
        c.Line(cx, y + 1, cx + 3, y + 4, black);
        c.VLine(cx, y + 1, 5, black);
    } else {
        c.VLine(cx, y + 1, 5, black);
        c.Line(cx, y + 5, cx - 3, y + 2, black);
        c.Line(cx, y + 5, cx + 3, y + 2, black);
    }

    // Half-sun dome resting cleanly on the horizon
    const int r = 5;
    for (int dy = -r; dy <= 0; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const int d2 = dx * dx + dy * dy;
            if (rising) {
                // Solid crisp rising sun dome
                if (d2 <= r * r) c.Pixel(cx + dx, hy + dy, black);
            } else {
                // Bold ring setting sun dome for immediate visual contrast
                if (d2 <= r * r && d2 >= (r - 2) * (r - 2)) {
                    c.Pixel(cx + dx, hy + dy, black);
                }
            }
        }
    }

    // Side & diagonal rays above horizon
    c.Line(cx - 8, hy - 2, cx - 6, hy - 2, black);
    c.Line(cx + 6, hy - 2, cx + 8, hy - 2, black);
    c.Line(cx - 6, hy - 6, cx - 4, hy - 4, black);
    c.Line(cx + 4, hy - 4, cx + 6, hy - 6, black);

    // Horizon line + subtle reflection ripple
    c.HLine(x + 1, hy, 20, black);
    c.HLine(x + 4, hy + 2, 14, black);
}

void DrawSolarMarker(HkCanvas& c, int cx, int cy, bool daytime) {
    if (daytime) {
        // White halo + bold sun disc with 8 short radiant rays
        c.FillCircle(cx, cy, 6, false);
        c.FillCircle(cx, cy, 4, true);
        c.FillCircle(cx, cy, 2, false);
        c.FillCircle(cx, cy, 1, true);
        c.HLine(cx - 7, cy, 2, true);
        c.HLine(cx + 6, cy, 2, true);
        c.VLine(cx, cy - 7, 2, true);
        c.VLine(cx, cy + 6, 2, true);
        c.Pixel(cx - 5, cy - 5, true);
        c.Pixel(cx + 5, cy - 5, true);
        c.Pixel(cx - 5, cy + 5, true);
        c.Pixel(cx + 5, cy + 5, true);
    } else {
        // White halo + crisp crescent moon below horizon
        c.FillCircle(cx, cy, 5, false);
        c.FillCircle(cx, cy, 4, true);
        c.FillCircle(cx + 2, cy - 1, 3, false);
    }
}

void DrawBatteryIcon(HkCanvas& c, int x, int y, int percent, bool charging,
                     bool valid, bool black) {
    // 20x10 battery shell + 2px terminal nub
    c.Rect(x, y + 1, 18, 10, black);
    c.FillRect(x + 18, y + 4, 2, 4, black);
    if (!valid) {
        c.Line(x + 3, y + 3, x + 14, y + 8, black);
        return;
    }
    const int pct = std::clamp(percent, 0, 100);
    const int fill_w = (pct * 14 + 50) / 100;
    if (fill_w > 0) {
        c.FillRect(x + 2, y + 3, fill_w, 6, black);
    }
    if (charging) {
        // Tiny charging indicator dot on left of battery
        c.FillRect(x - 4, y + 4, 2, 4, black);
    }
}

void DrawHkoWarningIcon(HkCanvas& c, int x, int y, int size,
                        const char* key, const char* code) {
    const char* k = key ? key : "";
    const char* cd = (code && code[0] != '\0') ? code : k;
    const int s = std::max(18, size);
    const int cx = x + s / 2;
    const int cy = y + s / 2;

    auto isCode = [&](const char* target) { return std::strcmp(cd, target) == 0; };
    auto isKey = [&](const char* target) { return std::strcmp(k, target) == 0; };

    // Determine whether emblem uses solid black inverted box (Black Rain, Red Fire, T10)
    const bool solid_bg = isCode("WRAINB") || isCode("WFIRER") || isCode("TC10");
    if (solid_bg) {
        c.FillRoundRect(x, y, s, s, 3, true);
    } else {
        c.FillRoundRect(x, y, s, s, 3, false);
        c.RoundRect(x, y, s, s, 3, true);
        // Double border for elevated Red Rain / T8 / T9 / Tsunami
        if (isCode("WRAINR") || isCode("TC9") || isCode("WTMW") ||
            std::strncmp(cd, "TC8", 3) == 0) {
            c.RoundRect(x + 1, y + 1, s - 2, s - 2, 2, true);
        }
    }
    const bool fg = !solid_bg;  // Ink color inside box

    // --- Tropical Cyclone Warning Signals (Official HKO Geometric Symbols) ---
    if (isCode("TC1")) {
        // Official T shape (No. 1 Standby)
        c.FillRect(cx - 6, y + 4, 13, 3, fg);
        c.FillRect(cx - 1, y + 7, 3, s - 11, fg);
        return;
    }
    if (isCode("TC3")) {
        // Official inverted T (No. 3 Strong Wind)
        c.FillRect(cx - 1, y + 4, 3, s - 11, fg);
        c.FillRect(cx - 6, y + s - 7, 13, 3, fg);
        return;
    }
    if (isCode("TC8NW")) {
        // Official No. 8 Northwest: single triangle pointing UP (▲)
        const HkPoint tri[3] = {
            {cx, y + 4},
            {x + 4, y + s - 5},
            {x + s - 5, y + s - 5},
        };
        c.FillPolygon(tri, 3, fg);
        return;
    }
    if (isCode("TC8SW")) {
        // Official No. 8 Southwest: single triangle pointing DOWN (▼)
        const HkPoint tri[3] = {
            {x + 4, y + 4},
            {x + s - 5, y + 4},
            {cx, y + s - 5},
        };
        c.FillPolygon(tri, 3, fg);
        return;
    }
    if (isCode("TC8NE")) {
        // Official No. 8 Northeast: two stacked triangles pointing UP (▲ over ▲)
        const int mid_y = y + s / 2;
        const HkPoint top_t[3] = {
            {cx, y + 3},
            {x + 5, mid_y},
            {x + s - 6, mid_y},
        };
        const HkPoint bot_t[3] = {
            {cx, mid_y},
            {x + 5, y + s - 4},
            {x + s - 6, y + s - 4},
        };
        c.FillPolygon(top_t, 3, fg);
        c.FillPolygon(bot_t, 3, fg);
        return;
    }
    if (isCode("TC8SE")) {
        // Official No. 8 Southeast: two stacked triangles pointing DOWN (▼ over ▼)
        const int mid_y = y + s / 2;
        const HkPoint top_t[3] = {
            {x + 5, y + 4},
            {x + s - 6, y + 4},
            {cx, mid_y},
        };
        const HkPoint bot_t[3] = {
            {x + 5, mid_y},
            {x + s - 6, mid_y},
            {cx, y + s - 4},
        };
        c.FillPolygon(top_t, 3, fg);
        c.FillPolygon(bot_t, 3, fg);
        return;
    }
    if (isCode("TC9")) {
        // Official No. 9 Increasing Gale: two opposed triangles tip-to-tip (hourglass)
        const HkPoint top_t[3] = {
            {x + 5, y + 4},
            {x + s - 6, y + 4},
            {cx, cy},
        };
        const HkPoint bot_t[3] = {
            {cx, cy},
            {x + 5, y + s - 5},
            {x + s - 6, y + s - 5},
        };
        c.FillPolygon(top_t, 3, fg);
        c.FillPolygon(bot_t, 3, fg);
        return;
    }
    if (isCode("TC10")) {
        // Official No. 10 Hurricane: bold cross (+) on solid black box
        c.FillRect(cx - 2, y + 4, 4, s - 8, fg);
        c.FillRect(x + 4, cy - 2, s - 8, 4, fg);
        return;
    }

    // --- Rainstorm Warning Signals (Amber / Red / Black) ---
    if (isKey("WRAIN") || isCode("WRAINA") || isCode("WRAINR") || isCode("WRAINB")) {
        // Cloud silhouette on top + rain drops below
        const int cloud_y = y + s * 36 / 100;
        if (solid_bg) {
            // Black Rainstorm: crisp white cloud + bold white rain lines
            c.FillCircle(cx - 4, cloud_y + 1, 3, false);
            c.FillCircle(cx, cloud_y - 1, 4, false);
            c.FillCircle(cx + 4, cloud_y + 1, 3, false);
            c.FillRect(cx - 4, cloud_y + 1, 9, 4, false);
            for (int i = -1; i <= 1; ++i) {
                c.ThickLine(cx + i * 4, cloud_y + 6, cx + i * 4 - 2, y + s - 4, 2, false);
            }
        } else {
            const bool red = isCode("WRAINR");
            c.FillCircle(cx - 4, cloud_y + 1, 3, true);
            c.FillCircle(cx, cloud_y - 1, 4, true);
            c.FillCircle(cx + 4, cloud_y + 1, 3, true);
            c.FillRect(cx - 4, cloud_y + 1, 9, 4, true);
            if (!red) {
                // Hollow cloud interior for Amber Rainstorm (visual contrast vs Red)
                c.FillCircle(cx - 4, cloud_y + 1, 2, false);
                c.FillCircle(cx, cloud_y - 1, 3, false);
                c.FillCircle(cx + 4, cloud_y + 1, 2, false);
                c.FillRect(cx - 4, cloud_y + 1, 8, 3, false);
            }
            for (int i = -1; i <= 1; ++i) {
                c.ThickLine(cx + i * 4, cloud_y + 6, cx + i * 4 - 2, y + s - 4,
                            red ? 2 : 1, true);
            }
        }
        return;
    }

    // --- Thunderstorm Warning (WTS) ---
    if (isKey("WTS") || isCode("WTS")) {
        const int cloud_y = y + 7;
        c.FillCircle(cx - 4, cloud_y + 1, 3, true);
        c.FillCircle(cx, cloud_y - 1, 4, true);
        c.FillCircle(cx + 4, cloud_y + 1, 3, true);
        c.FillRect(cx - 4, cloud_y + 1, 9, 3, true);
        DrawLightningBolt(c, cx, y + s - 6, 10, true);
        return;
    }

    // --- Strong Monsoon Signal (WMSGNL): Official HKO Black Ball ---
    if (isKey("WMSGNL") || isCode("WMSGNL")) {
        c.FillCircle(cx, cy, s * 28 / 100, true);
        return;
    }

    // --- Special Announcement on Flooding in Northern New Territories (WFNTSA) ---
    if (isKey("WFNTSA") || isCode("WFNTSA")) {
        // Roof + house above two wavy flood lines
        const HkPoint roof[3] = {{cx, y + 4}, {cx - 6, y + 9}, {cx + 6, y + 9}};
        c.FillPolygon(roof, 3, true);
        c.FillRect(cx - 4, y + 9, 9, 4, true);
        for (int row = 0; row < 2; ++row) {
            const int wy = y + s - 7 + row * 3;
            for (int px = x + 4; px < x + s - 4; ++px) {
                c.Pixel(px, wy + (((px - x) / 3) & 1), true);
            }
        }
        return;
    }

    // --- Landslip Warning (WL): Slope + tumbling rocks ---
    if (isKey("WL") || isCode("WL")) {
        const HkPoint slope[3] = {
            {x + 4, y + 5},
            {x + 4, y + s - 5},
            {x + s - 6, y + s - 5},
        };
        c.FillPolygon(slope, 3, true);
        c.FillCircle(cx + 3, y + 8, 2, true);
        c.FillCircle(cx + 6, cy + 1, 2, true);
        c.Line(cx, y + 5, cx + 6, cy - 2, true);
        return;
    }

    // --- Fire Danger Warning (WFIREY / WFIRER): Flame ---
    if (isKey("WFIRE") || isCode("WFIREY") || isCode("WFIRER")) {
        const HkPoint flame[5] = {
            {cx, y + 4},
            {cx - 5, cy + 2},
            {cx - 3, y + s - 5},
            {cx + 3, y + s - 5},
            {cx + 5, cy + 2},
        };
        c.FillPolygon(flame, 5, fg);
        if (!solid_bg) {
            c.FillCircle(cx, cy + 3, 2, false);
        }
        return;
    }

    // --- Very Hot Weather Warning (WHOT) ---
    if (isKey("WHOT") || isCode("WHOT")) {
        DrawThermometer(c, cx - 3, cy, s - 4, true);
        c.FillCircle(cx + 5, y + 8, 2, true);
        c.HLine(cx + 2, y + 8, 7, true);
        c.VLine(cx + 5, y + 5, 7, true);
        return;
    }

    // --- Cold Weather Warning (WCOLD) ---
    if (isKey("WCOLD") || isCode("WCOLD")) {
        DrawThermometer(c, cx - 3, cy, s - 4, false);
        c.HLine(cx + 2, cy, 7, true);
        c.VLine(cx + 5, cy - 3, 7, true);
        return;
    }

    // --- Frost Warning (WFROST) ---
    if (isKey("WFROST") || isCode("WFROST")) {
        const int r = s * 30 / 100;
        c.Line(cx - r, cy, cx + r, cy, true);
        c.Line(cx, cy - r, cx, cy + r, true);
        c.Line(cx - r * 7 / 10, cy - r * 7 / 10, cx + r * 7 / 10, cy + r * 7 / 10, true);
        c.Line(cx + r * 7 / 10, cy - r * 7 / 10, cx - r * 7 / 10, cy + r * 7 / 10, true);
        return;
    }

    // --- Tsunami Warning (WTMW): Breaking wave ---
    if (isKey("WTMW") || isCode("WTMW")) {
        c.Circle(cx - 1, cy + 1, 5, true);
        c.FillRect(cx - 6, cy + 2, 12, 4, true);
        c.FillRect(cx, cy - 4, 6, 5, false);
        c.ThickLine(x + 4, y + s - 6, x + s - 5, y + s - 6, 2, true);
        return;
    }

    // Fallback generic warning triangle
    DrawWarningTriangle(c, cx, cy, s - 8, fg);
}

void DrawMoonPhaseIcon(HkCanvas& c, int cx, int cy, int r, float phase_01) {
    if (r < 4) return;
    double p = std::fmod(static_cast<double>(phase_01), 1.0);
    if (p < 0.0) p += 1.0;

    constexpr double kTwoPi = 6.2831853071795864769;
    const bool waxing = (p < 0.5);
    const double cos_p = std::cos(kTwoPi * p);
    const double r_f = static_cast<double>(r);

    // Paint spherical lunar terminator pixel-by-pixel for crisp Northern Hemisphere phase art.
    for (int dy = -r; dy <= r; ++dy) {
        const double dy_f = static_cast<double>(dy);
        const double rem = r_f * r_f - dy_f * dy_f;
        if (rem < 0.0) continue;
        const double half_w = std::sqrt(rem);
        const double term_x = waxing ? (half_w * cos_p) : (-half_w * cos_p);
        const int x_lo = static_cast<int>(std::ceil(-half_w));
        const int x_hi = static_cast<int>(std::floor(half_w));
        for (int dx = x_lo; dx <= x_hi; ++dx) {
            const double dx_f = static_cast<double>(dx);
            const bool lit = waxing ? (dx_f >= term_x) : (dx_f <= term_x);
            c.Pixel(cx + dx, cy + dy, !lit);
        }
    }

    // Crisp outer lunar limb ring so both Full Moon & New Moon read sharply on E-Paper
    c.Circle(cx, cy, r, true);
}

void DrawCycloneMarker(HkCanvas& c, int cx, int cy, int r) {
    if (r < 3) r = 3;
    // White halo so the typhoon eye pops sharply over coastlines & range rings
    c.FillCircle(cx, cy, r + 2, false);
    c.FillCircle(cx, cy, r, true);
    if (r >= 5) {
        c.FillCircle(cx, cy, 1, false);  // Crisp eye of the storm
    }
    // Two authentic Northern-Hemisphere counter-clockwise spiral arms
    c.Line(cx, cy - r, cx + r + 1, cy - r - 1, true);
    c.Line(cx + 1, cy - r + 1, cx + r + 1, cy - r, true);
    c.Line(cx, cy + r, cx - r - 1, cy + r + 1, true);
    c.Line(cx - 1, cy + r - 1, cx - r - 1, cy + r, true);
}

void DrawHkStarMarker(HkCanvas& c, int cx, int cy) {
    // High-contrast haloed diamond marker for Hong Kong on the regional basin map
    c.FillCircle(cx, cy, 5, false);
    const HkPoint dia[4] = {
        {cx, cy - 4},
        {cx + 4, cy},
        {cx, cy + 4},
        {cx - 4, cy},
    };
    c.FillPolygon(dia, 4, true);
    c.Pixel(cx, cy, false);
}

}  // namespace hk_icons
