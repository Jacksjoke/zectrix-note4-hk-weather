#ifndef HK_CANVAS_H_
#define HK_CANVAS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct ZFontView {
    const uint8_t* raw = nullptr;
    size_t raw_size = 0;
    uint16_t glyph_count = 0;
    uint8_t line_height = 14;
    uint8_t baseline = 12;
    uint8_t max_width = 14;

    bool valid() const { return raw != nullptr && glyph_count > 0; }
};

struct HkPoint {
    int x;
    int y;
};

enum class HkDitherMode : uint8_t {
    kLight25 = 0,    // Subtle 1-in-4 dot pattern (great for land fill on e-paper)
    kSparse12 = 1,   // Very subtle 1-in-8 dot pattern
    kChecker50 = 2,  // 50% checkerboard gray
    kHatchDiag = 3,  // Crisp 45-deg diagonal hatching (1-in-4)
    kHatchWide = 4,  // Airy 45-deg diagonal hatching (1-in-6, great for chart bands)
};

class HkCanvas {
public:
    static constexpr int kWidth = 400;
    static constexpr int kHeight = 300;
    static constexpr int kStride = kWidth / 8;
    static constexpr size_t kFrameBytes = kStride * kHeight;

    HkCanvas() { Clear(true); }

    void Clear(bool white = true);

    // 1bpp EPD pixel ops (1 = white, 0 = black in buffer)
    void Pixel(int x, int y, bool black = true);
    bool IsBlack(int x, int y) const;

    void HLine(int x, int y, int w, bool black = true);
    void VLine(int x, int y, int h, bool black = true);
    void DashedHLine(int x, int y, int w, int dash = 2, int gap = 2, bool black = true);
    void DashedVLine(int x, int y, int h, int dash = 2, int gap = 2, bool black = true);
    void Line(int x0, int y0, int x1, int y1, bool black = true);
    void ThickLine(int x0, int y0, int x1, int y1, int thickness, bool black = true);
    // Draws a 1px black line with a subtle white halo for legibility over stippled maps.
    void HaloLine(int x0, int y0, int x1, int y1);
    // Smooth Catmull-Rom curve clamped against overshooting consecutive extrema.
    void DrawSmoothCurve(const HkPoint* pts, size_t count, int thickness,
                         bool black = true);
    // Dithered/hatched fill between two X-monotone curves (e.g. max/min temp band).
    void FillBandBetween(const HkPoint* top_pts, const HkPoint* bot_pts,
                         size_t count, HkDitherMode mode);

    void Rect(int x, int y, int w, int h, bool black = true);
    void FillRect(int x, int y, int w, int h, bool black = true);
    void RoundRect(int x, int y, int w, int h, int r, bool black = true);
    void FillRoundRect(int x, int y, int w, int h, int r, bool black = true);
    void FillDitherRect(int x, int y, int w, int h, HkDitherMode mode);

    void Circle(int cx, int cy, int r, bool black = true);
    void FillCircle(int cx, int cy, int r, bool black = true);

    void DrawPolyline(const HkPoint* pts, size_t count, bool closed, bool black = true);
    void FillPolygon(const HkPoint* pts, size_t count, bool black = true);
    void FillPolygonDither(const HkPoint* pts, size_t count, HkDitherMode mode);

    // UTF-8 bitmap font loading & rendering
    static bool LoadFont(const uint8_t* data, size_t size, ZFontView* out);

    int MeasureText(const ZFontView& font, const char* utf8) const;
    int DrawText(const ZFontView& font, int x, int y, const char* utf8,
                 bool black = true);
    int DrawTextRight(const ZFontView& font, int right_x, int y,
                      const char* utf8, bool black = true);
    int DrawTextCentered(const ZFontView& font, int center_x, int y,
                         const char* utf8, bool black = true);
    int DrawTextTruncated(const ZFontView& font, int x, int y, int max_w,
                          const char* utf8, bool black = true);
    // Returns number of lines drawn.
    int DrawTextWrapped(const ZFontView& font, int x, int y, int max_w,
                        int max_lines, int line_gap, const char* utf8,
                        bool black = true);

    // Extract tightly-packed 1bpp region for zectrix_epd_refresh_partial_1bpp.
    std::vector<uint8_t> ExtractPatch(int x, int y, int w, int h) const;

    const uint8_t* data() const { return pixels_.data(); }
    size_t size() const { return pixels_.size(); }

private:
    bool DitherPixel(int x, int y, HkDitherMode mode) const;

    std::array<uint8_t, kFrameBytes> pixels_ = {};
};

#endif  // HK_CANVAS_H_
