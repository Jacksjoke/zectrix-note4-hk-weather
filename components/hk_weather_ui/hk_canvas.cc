#include "hk_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

#pragma pack(push, 1)
struct ZFontHeader {
    uint8_t magic[4];
    uint16_t glyph_count;
    uint8_t line_height;
    uint8_t baseline;
    uint8_t max_width;
    uint8_t flags;
    uint16_t reserved;
};

struct ZFontGlyphRecord {
    uint32_t codepoint;
    uint32_t data_offset;
    uint8_t advance;
    uint8_t width;
    uint8_t height;
    int8_t x_offset;
    int8_t y_offset;
    uint8_t reserved[3];
};
#pragma pack(pop)

static_assert(sizeof(ZFontHeader) == 12, "ZFontHeader must be 12 bytes");
static_assert(sizeof(ZFontGlyphRecord) == 16, "ZFontGlyphRecord must be 16 bytes");

uint32_t NextUtf8(const char** p) {
    const unsigned char* s = reinterpret_cast<const unsigned char*>(*p);
    if (*s == 0) return 0;
    uint32_t cp = 0;
    if ((s[0] & 0x80) == 0) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        cp = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        cp = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
             ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

const ZFontGlyphRecord* FindGlyph(const ZFontView& font, uint32_t cp) {
    if (!font.valid()) return nullptr;
    const auto* recs = reinterpret_cast<const ZFontGlyphRecord*>(
        font.raw + sizeof(ZFontHeader));
    size_t lo = 0;
    size_t hi = font.glyph_count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (recs[mid].codepoint < cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo < font.glyph_count && recs[lo].codepoint == cp) {
        return &recs[lo];
    }
    return nullptr;
}

const uint8_t* GlyphBitmapPtr(const ZFontView& font, const ZFontGlyphRecord* rec) {
    const size_t table_end =
        sizeof(ZFontHeader) + static_cast<size_t>(font.glyph_count) * sizeof(ZFontGlyphRecord);
    const size_t offset = table_end + rec->data_offset;
    const size_t stride = (rec->width + 7U) / 8U;
    if (offset + stride * rec->height > font.raw_size) {
        return nullptr;
    }
    return font.raw + offset;
}

}  // namespace

void HkCanvas::Clear(bool white) {
    pixels_.fill(white ? 0xFF : 0x00);
}

void HkCanvas::Pixel(int x, int y, bool black) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
    uint8_t& byte = pixels_[static_cast<size_t>(y) * kStride + (x >> 3)];
    const uint8_t mask = static_cast<uint8_t>(1U << (7 - (x & 7)));
    if (black) {
        byte &= static_cast<uint8_t>(~mask);
    } else {
        byte |= mask;
    }
}

bool HkCanvas::IsBlack(int x, int y) const {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return false;
    const uint8_t byte = pixels_[static_cast<size_t>(y) * kStride + (x >> 3)];
    return ((byte >> (7 - (x & 7))) & 1U) == 0;
}

void HkCanvas::HLine(int x, int y, int w, bool black) {
    if (y < 0 || y >= kHeight || w <= 0) return;
    const int x0 = std::max(0, x);
    const int x1 = std::min(kWidth, x + w);
    for (int px = x0; px < x1; ++px) Pixel(px, y, black);
}

void HkCanvas::VLine(int x, int y, int h, bool black) {
    if (x < 0 || x >= kWidth || h <= 0) return;
    const int y0 = std::max(0, y);
    const int y1 = std::min(kHeight, y + h);
    for (int py = y0; py < y1; ++py) Pixel(x, py, black);
}

void HkCanvas::DashedHLine(int x, int y, int w, int dash, int gap, bool black) {
    if (y < 0 || y >= kHeight || w <= 0) return;
    const int period = std::max(1, dash + gap);
    for (int i = 0; i < w; ++i) {
        if ((i % period) < dash) Pixel(x + i, y, black);
    }
}

void HkCanvas::DashedVLine(int x, int y, int h, int dash, int gap, bool black) {
    if (x < 0 || x >= kWidth || h <= 0) return;
    const int period = std::max(1, dash + gap);
    for (int i = 0; i < h; ++i) {
        if ((i % period) < dash) Pixel(x, y + i, black);
    }
}

void HkCanvas::Line(int x0, int y0, int x1, int y1, bool black) {
    const int dx = std::abs(x1 - x0);
    const int sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0);
    const int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        Pixel(x0, y0, black);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void HkCanvas::ThickLine(int x0, int y0, int x1, int y1, int thickness, bool black) {
    if (thickness <= 1) {
        Line(x0, y0, x1, y1, black);
        return;
    }
    const int dx = std::abs(x1 - x0);
    const int sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0);
    const int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    const int r = thickness / 2;
    while (true) {
        FillCircle(x0, y0, r, black);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void HkCanvas::HaloLine(int x0, int y0, int x1, int y1) {
    // Draw clean white halo (horizontal + vertical 1px neighbors) then crisp black core.
    const int dx = std::abs(x1 - x0);
    const int dy = std::abs(y1 - y0);
    if (dx >= dy) {
        Line(x0, y0 - 1, x1, y1 - 1, false);
        Line(x0, y0 + 1, x1, y1 + 1, false);
    } else {
        Line(x0 - 1, y0, x1 - 1, y1, false);
        Line(x0 + 1, y0, x1 + 1, y1, false);
    }
    Line(x0, y0, x1, y1, true);
}

void HkCanvas::DrawSmoothCurve(const HkPoint* pts, size_t count, int thickness,
                               bool black) {
    if (!pts || count < 2) return;
    constexpr int kSteps = 10;
    for (size_t i = 0; i + 1 < count; ++i) {
        const HkPoint& p0 = (i > 0) ? pts[i - 1] : pts[i];
        const HkPoint& p1 = pts[i];
        const HkPoint& p2 = pts[i + 1];
        const HkPoint& p3 = (i + 2 < count) ? pts[i + 2] : pts[i + 1];

        const int seg_min_y = std::min(p1.y, p2.y);
        const int seg_max_y = std::max(p1.y, p2.y);

        int prev_x = p1.x;
        int prev_y = p1.y;
        for (int s = 1; s <= kSteps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(kSteps);
            const float t2 = t * t;
            const float t3 = t2 * t;
            const float fx =
                0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                        (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                        (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
            const float fy =
                0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t +
                        (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                        (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
            const int nx = static_cast<int>(std::lround(fx));
            // Clamp Y within [min(p1,p2), max(p1,p2)] so spline never invents false peaks.
            const int ny = std::clamp(static_cast<int>(std::lround(fy)), seg_min_y, seg_max_y);
            if (thickness <= 1) {
                Line(prev_x, prev_y, nx, ny, black);
            } else {
                ThickLine(prev_x, prev_y, nx, ny, thickness, black);
            }
            prev_x = nx;
            prev_y = ny;
        }
    }
}

void HkCanvas::FillBandBetween(const HkPoint* top_pts, const HkPoint* bot_pts,
                               size_t count, HkDitherMode mode) {
    if (!top_pts || !bot_pts || count < 2) return;
    // Build closed polygon from top left->right and bottom right->left using smooth samples.
    constexpr int kSteps = 6;
    std::vector<HkPoint> poly;
    poly.reserve(count * kSteps * 2);

    auto sample_curve = [&](const HkPoint* pts, bool reverse) {
        if (!reverse) {
            poly.push_back(pts[0]);
            for (size_t i = 0; i + 1 < count; ++i) {
                const HkPoint& p0 = (i > 0) ? pts[i - 1] : pts[i];
                const HkPoint& p1 = pts[i];
                const HkPoint& p2 = pts[i + 1];
                const HkPoint& p3 = (i + 2 < count) ? pts[i + 2] : pts[i + 1];
                const int lo_y = std::min(p1.y, p2.y);
                const int hi_y = std::max(p1.y, p2.y);
                for (int s = 1; s <= kSteps; ++s) {
                    const float t = static_cast<float>(s) / static_cast<float>(kSteps);
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    const float fx =
                        0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                                (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                                (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
                    const float fy =
                        0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t +
                                (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                                (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
                    poly.push_back({static_cast<int>(std::lround(fx)),
                                    std::clamp(static_cast<int>(std::lround(fy)), lo_y, hi_y)});
                }
            }
        } else {
            const size_t start_idx = poly.size();
            poly.push_back(pts[0]);
            for (size_t i = 0; i + 1 < count; ++i) {
                const HkPoint& p0 = (i > 0) ? pts[i - 1] : pts[i];
                const HkPoint& p1 = pts[i];
                const HkPoint& p2 = pts[i + 1];
                const HkPoint& p3 = (i + 2 < count) ? pts[i + 2] : pts[i + 1];
                const int lo_y = std::min(p1.y, p2.y);
                const int hi_y = std::max(p1.y, p2.y);
                for (int s = 1; s <= kSteps; ++s) {
                    const float t = static_cast<float>(s) / static_cast<float>(kSteps);
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    const float fx =
                        0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                                (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                                (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
                    const float fy =
                        0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t +
                                (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                                (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
                    poly.push_back({static_cast<int>(std::lround(fx)),
                                    std::clamp(static_cast<int>(std::lround(fy)), lo_y, hi_y)});
                }
            }
            std::reverse(poly.begin() + static_cast<std::ptrdiff_t>(start_idx), poly.end());
        }
    };

    sample_curve(top_pts, false);
    sample_curve(bot_pts, true);
    FillPolygonDither(poly.data(), poly.size(), mode);
}

void HkCanvas::Rect(int x, int y, int w, int h, bool black) {
    if (w <= 0 || h <= 0) return;
    HLine(x, y, w, black);
    HLine(x, y + h - 1, w, black);
    VLine(x, y, h, black);
    VLine(x + w - 1, y, h, black);
}

void HkCanvas::FillRect(int x, int y, int w, int h, bool black) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kWidth, x + w);
    const int y1 = std::min(kHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            Pixel(px, py, black);
        }
    }
}

void HkCanvas::RoundRect(int x, int y, int w, int h, int r, bool black) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    if (r <= 0) {
        Rect(x, y, w, h, black);
        return;
    }
    HLine(x + r, y, w - 2 * r, black);
    HLine(x + r, y + h - 1, w - 2 * r, black);
    VLine(x, y + r, h - 2 * r, black);
    VLine(x + w - 1, y + r, h - 2 * r, black);

    int cx = 0;
    int cy = r;
    int d = 3 - 2 * r;
    while (cy >= cx) {
        Pixel(x + r - cx, y + r - cy, black);
        Pixel(x + r - cy, y + r - cx, black);
        Pixel(x + w - 1 - r + cx, y + r - cy, black);
        Pixel(x + w - 1 - r + cy, y + r - cx, black);
        Pixel(x + r - cx, y + h - 1 - r + cy, black);
        Pixel(x + r - cy, y + h - 1 - r + cx, black);
        Pixel(x + w - 1 - r + cx, y + h - 1 - r + cy, black);
        Pixel(x + w - 1 - r + cy, y + h - 1 - r + cx, black);
        ++cx;
        if (d > 0) {
            --cy;
            d = d + 4 * (cx - cy) + 10;
        } else {
            d = d + 4 * cx + 6;
        }
    }
}

void HkCanvas::FillRoundRect(int x, int y, int w, int h, int r, bool black) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    if (r <= 0) {
        FillRect(x, y, w, h, black);
        return;
    }
    FillRect(x, y + r, w, h - 2 * r, black);
    FillRect(x + r, y, w - 2 * r, r, black);
    FillRect(x + r, y + h - r, w - 2 * r, r, black);

    for (int dy = 0; dy <= r; ++dy) {
        const int dx = static_cast<int>(std::floor(std::sqrt(static_cast<double>(r * r - dy * dy)) + 0.5));
        HLine(x + r - dx, y + r - dy, w - 2 * (r - dx), black);
        HLine(x + r - dx, y + h - 1 - r + dy, w - 2 * (r - dx), black);
    }
}

bool HkCanvas::DitherPixel(int x, int y, HkDitherMode mode) const {
    switch (mode) {
        case HkDitherMode::kChecker50:
            return ((x + y) & 1) == 0;
        case HkDitherMode::kLight25:
            return ((x & 1) == 0) && ((y & 1) == 0);
        case HkDitherMode::kSparse12:
            return (((x + (y & 2)) & 3) == 0) && ((y & 1) == 0);
        case HkDitherMode::kHatchDiag:
            return ((x + y) & 3) == 0;
        case HkDitherMode::kHatchWide:
            return ((x + y) % 6) == 0;
    }
    return false;
}

void HkCanvas::FillDitherRect(int x, int y, int w, int h, HkDitherMode mode) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kWidth, x + w);
    const int y1 = std::min(kHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            if (DitherPixel(px, py, mode)) {
                Pixel(px, py, true);
            }
        }
    }
}

void HkCanvas::Circle(int cx, int cy, int r, bool black) {
    if (r <= 0) {
        Pixel(cx, cy, black);
        return;
    }
    int x = 0;
    int y = r;
    int d = 3 - 2 * r;
    while (y >= x) {
        Pixel(cx + x, cy + y, black);
        Pixel(cx - x, cy + y, black);
        Pixel(cx + x, cy - y, black);
        Pixel(cx - x, cy - y, black);
        Pixel(cx + y, cy + x, black);
        Pixel(cx - y, cy + x, black);
        Pixel(cx + y, cy - x, black);
        Pixel(cx - y, cy - x, black);
        ++x;
        if (d > 0) {
            --y;
            d = d + 4 * (x - y) + 10;
        } else {
            d = d + 4 * x + 6;
        }
    }
}

void HkCanvas::FillCircle(int cx, int cy, int r, bool black) {
    if (r <= 0) {
        Pixel(cx, cy, black);
        return;
    }
    for (int dy = -r; dy <= r; ++dy) {
        const int dx = static_cast<int>(std::floor(std::sqrt(static_cast<double>(r * r - dy * dy)) + 0.5));
        HLine(cx - dx, cy + dy, dx * 2 + 1, black);
    }
}

void HkCanvas::DrawPolyline(const HkPoint* pts, size_t count, bool closed, bool black) {
    if (!pts || count < 2) return;
    for (size_t i = 0; i + 1 < count; ++i) {
        Line(pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, black);
    }
    if (closed) {
        Line(pts[count - 1].x, pts[count - 1].y, pts[0].x, pts[0].y, black);
    }
}

void HkCanvas::FillPolygon(const HkPoint* pts, size_t count, bool black) {
    if (!pts || count < 3) return;
    int min_y = pts[0].y, max_y = pts[0].y;
    for (size_t i = 1; i < count; ++i) {
        min_y = std::min(min_y, pts[i].y);
        max_y = std::max(max_y, pts[i].y);
    }
    min_y = std::max(0, min_y);
    max_y = std::min(kHeight - 1, max_y);

    std::vector<int> xs;
    xs.reserve(count);
    for (int y = min_y; y <= max_y; ++y) {
        xs.clear();
        for (size_t i = 0, j = count - 1; i < count; j = i++) {
            const int yi = pts[i].y;
            const int yj = pts[j].y;
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                const float x = pts[i].x +
                                static_cast<float>(y - yi) * (pts[j].x - pts[i].x) /
                                    static_cast<float>(yj - yi);
                xs.push_back(static_cast<int>(std::lround(x)));
            }
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            HLine(xs[k], y, xs[k + 1] - xs[k] + 1, black);
        }
    }
}

void HkCanvas::FillPolygonDither(const HkPoint* pts, size_t count, HkDitherMode mode) {
    if (!pts || count < 3) return;
    int min_y = pts[0].y, max_y = pts[0].y;
    for (size_t i = 1; i < count; ++i) {
        min_y = std::min(min_y, pts[i].y);
        max_y = std::max(max_y, pts[i].y);
    }
    min_y = std::max(0, min_y);
    max_y = std::min(kHeight - 1, max_y);

    std::vector<int> xs;
    xs.reserve(count);
    for (int y = min_y; y <= max_y; ++y) {
        xs.clear();
        for (size_t i = 0, j = count - 1; i < count; j = i++) {
            const int yi = pts[i].y;
            const int yj = pts[j].y;
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                const float x = pts[i].x +
                                static_cast<float>(y - yi) * (pts[j].x - pts[i].x) /
                                    static_cast<float>(yj - yi);
                xs.push_back(static_cast<int>(std::lround(x)));
            }
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const int x0 = std::max(0, xs[k]);
            const int x1 = std::min(kWidth - 1, xs[k + 1]);
            for (int px = x0; px <= x1; ++px) {
                if (DitherPixel(px, y, mode)) {
                    Pixel(px, y, true);
                }
            }
        }
    }
}

bool HkCanvas::LoadFont(const uint8_t* data, size_t size, ZFontView* out) {
    if (!data || !out || size < sizeof(ZFontHeader)) return false;
    ZFontHeader hdr = {};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (std::memcmp(hdr.magic, "ZFN1", 4) != 0) return false;
    const size_t min_size =
        sizeof(ZFontHeader) + static_cast<size_t>(hdr.glyph_count) * sizeof(ZFontGlyphRecord);
    if (size < min_size) return false;

    out->raw = data;
    out->raw_size = size;
    out->glyph_count = hdr.glyph_count;
    out->line_height = hdr.line_height;
    out->baseline = hdr.baseline;
    out->max_width = hdr.max_width;
    return true;
}

int HkCanvas::MeasureText(const ZFontView& font, const char* utf8) const {
    if (!font.valid() || !utf8) return 0;
    int width = 0;
    const char* p = utf8;
    while (*p != '\0') {
        const uint32_t cp = NextUtf8(&p);
        if (cp == '\n' || cp == '\r') break;
        if (cp == 0x00B0 && font.line_height <= 22) {
            width += (font.line_height >= 16) ? 6 : 5;
            continue;
        }
        const ZFontGlyphRecord* rec = FindGlyph(font, cp);
        if (!rec) rec = FindGlyph(font, '?');
        if (rec) width += rec->advance;
    }
    return width;
}

int HkCanvas::DrawText(const ZFontView& font, int x, int y, const char* utf8, bool black) {
    if (!font.valid() || !utf8) return 0;
    int cursor_x = x;
    const char* p = utf8;
    while (*p != '\0') {
        const uint32_t cp = NextUtf8(&p);
        if (cp == '\n' || cp == '\r') break;
        // Render crisp vector hollow ring for U+00B0 (°) on small/medium UI fonts
        // so degree symbols never look flat or smudged on 1bpp e-paper.
        if (cp == 0x00B0 && font.line_height <= 22) {
            const int d = (font.line_height >= 16) ? 4 : 3;  // 4x4 or 3x3 ring
            const int rx = cursor_x + 1;
            const int ry = y + ((font.line_height >= 16) ? 3 : 2);
            if (d == 4) {
                HLine(rx + 1, ry, 2, black);
                HLine(rx + 1, ry + 3, 2, black);
                VLine(rx, ry + 1, 2, black);
                VLine(rx + 3, ry + 1, 2, black);
                cursor_x += 6;
            } else {
                Pixel(rx + 1, ry, black);
                Pixel(rx, ry + 1, black);
                Pixel(rx + 2, ry + 1, black);
                Pixel(rx + 1, ry + 2, black);
                cursor_x += 5;
            }
            continue;
        }
        const ZFontGlyphRecord* rec = FindGlyph(font, cp);
        if (!rec) rec = FindGlyph(font, '?');
        if (!rec) continue;

        if (rec->width > 0 && rec->height > 0) {
            const uint8_t* bmp = GlyphBitmapPtr(font, rec);
            if (bmp) {
                const int stride = (rec->width + 7) / 8;
                const int gx0 = cursor_x + rec->x_offset;
                const int gy0 = y + rec->y_offset;
                for (int row = 0; row < rec->height; ++row) {
                    const uint8_t* row_ptr = bmp + row * stride;
                    for (int col = 0; col < rec->width; ++col) {
                        if ((row_ptr[col >> 3] & (1U << (7 - (col & 7)))) != 0) {
                            Pixel(gx0 + col, gy0 + row, black);
                        }
                    }
                }
            }
        }
        cursor_x += rec->advance;
    }
    return cursor_x - x;
}

int HkCanvas::DrawTextRight(const ZFontView& font, int right_x, int y,
                            const char* utf8, bool black) {
    const int w = MeasureText(font, utf8);
    return DrawText(font, right_x - w, y, utf8, black);
}

int HkCanvas::DrawTextCentered(const ZFontView& font, int center_x, int y,
                               const char* utf8, bool black) {
    const int w = MeasureText(font, utf8);
    return DrawText(font, center_x - w / 2, y, utf8, black);
}

int HkCanvas::DrawTextTruncated(const ZFontView& font, int x, int y, int max_w,
                                const char* utf8, bool black) {
    if (!font.valid() || !utf8 || max_w <= 0) return 0;
    if (MeasureText(font, utf8) <= max_w) {
        return DrawText(font, x, y, utf8, black);
    }

    const int ell_w = MeasureText(font, "…");
    const int budget = std::max(0, max_w - ell_w);
    std::string out;
    int cur_w = 0;
    const char* p = utf8;
    while (*p != '\0') {
        const char* prev = p;
        const uint32_t cp = NextUtf8(&p);
        if (cp == '\n' || cp == '\r') break;
        const ZFontGlyphRecord* rec = FindGlyph(font, cp);
        if (!rec) rec = FindGlyph(font, '?');
        const int adv = rec ? rec->advance : 0;
        if (cur_w + adv > budget) break;
        out.append(prev, static_cast<size_t>(p - prev));
        cur_w += adv;
    }
    out += "…";
    return DrawText(font, x, y, out.c_str(), black);
}

int HkCanvas::DrawTextWrapped(const ZFontView& font, int x, int y, int max_w,
                              int max_lines, int line_gap, const char* utf8,
                              bool black) {
    if (!font.valid() || !utf8 || max_w <= 0 || max_lines <= 0) return 0;

    int line = 0;
    const char* p = utf8;
    while (*p != '\0' && line < max_lines) {
        while (*p == ' ' || *p == '\r') ++p;
        if (*p == '\0') break;
        if (*p == '\n') {
            ++p;
            ++line;
            continue;
        }

        const bool last_line = (line == max_lines - 1);
        const int ell_w = last_line ? MeasureText(font, "…") : 0;

        std::string current;
        int cur_w = 0;
        const char* line_end = p;
        size_t last_space_len = 0;
        const char* last_space_ptr = nullptr;
        bool truncated = false;

        while (*p != '\0') {
            if (*p == '\n') {
                ++p;
                break;
            }
            if (*p == '\r') {
                ++p;
                continue;
            }
            const char* char_start = p;
            const uint32_t cp = NextUtf8(&p);
            int adv = 0;
            if (cp == 0x00B0 && font.line_height <= 22) {
                adv = (font.line_height >= 16) ? 6 : 5;
            } else {
                const ZFontGlyphRecord* rec = FindGlyph(font, cp);
                if (!rec) rec = FindGlyph(font, '?');
                adv = rec ? rec->advance : 0;
            }

            if (cur_w + adv > max_w) {
                p = char_start;
                // Clean English word-boundary wrap (avoid splitting ASCII words mid-word)
                if (!last_line && cp < 0x80 && cp != ' ' &&
                    last_space_ptr != nullptr && last_space_len > 0) {
                    current.resize(last_space_len);
                    p = last_space_ptr;
                    break;
                }
                if (last_line) {
                    // Trim back if needed so ellipsis fits cleanly
                    while (!current.empty() && cur_w + ell_w > max_w) {
                        size_t cut = current.size() - 1;
                        while (cut > 0 && (static_cast<unsigned char>(current[cut]) & 0xC0) == 0x80) {
                            --cut;
                        }
                        const char* tmp = current.c_str() + cut;
                        const uint32_t popped = NextUtf8(&tmp);
                        int padv = 0;
                        if (popped == 0x00B0 && font.line_height <= 22) {
                            padv = (font.line_height >= 16) ? 6 : 5;
                        } else {
                            const ZFontGlyphRecord* prec = FindGlyph(font, popped);
                            padv = prec ? prec->advance : 0;
                        }
                        cur_w -= padv;
                        current.resize(cut);
                    }
                    truncated = true;
                }
                break;
            }
            if (cp == ' ') {
                last_space_len = current.size();
                last_space_ptr = p;
            }
            current.append(char_start, static_cast<size_t>(p - char_start));
            cur_w += adv;
            line_end = p;
        }
        (void)line_end;
        if (truncated && *p != '\0') {
            current += "…";
        }
        DrawText(font, x, y + line * (font.line_height + line_gap), current.c_str(), black);
        ++line;
    }
    return line;
}

std::vector<uint8_t> HkCanvas::ExtractPatch(int x, int y, int w, int h) const {
    const int x0 = std::clamp(x, 0, kWidth);
    const int y0 = std::clamp(y, 0, kHeight);
    const int x1 = std::clamp(x + w, x0, kWidth);
    const int y1 = std::clamp(y + h, y0, kHeight);
    const int pw = x1 - x0;
    const int ph = y1 - y0;
    const int stride = (pw + 7) / 8;
    std::vector<uint8_t> patch(static_cast<size_t>(stride * ph), 0xFF);
    for (int row = 0; row < ph; ++row) {
        for (int col = 0; col < pw; ++col) {
            if (IsBlack(x0 + col, y0 + row)) {
                patch[static_cast<size_t>(row) * stride + (col >> 3)] &=
                    static_cast<uint8_t>(~(1U << (7 - (col & 7))));
            }
        }
    }
    return patch;
}
