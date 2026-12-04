#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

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

std::vector<uint32_t> LoadCodepoints(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "Failed to open codepoints file: %s\n", path);
        std::exit(1);
    }
    std::vector<uint32_t> cps;
    unsigned int cp = 0;
    while (std::fscanf(f, "%x", &cp) == 1) {
        cps.push_back(static_cast<uint32_t>(cp));
    }
    std::fclose(f);
    std::sort(cps.begin(), cps.end());
    cps.erase(std::unique(cps.begin(), cps.end()), cps.end());
    return cps;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 6) {
        std::fprintf(stderr,
                     "Usage: %s <font_name> <size_px> <threshold> <codepoints.txt> <out.zfont>\n",
                     argv[0]);
        return 1;
    }

    @autoreleasepool {
        NSString* fontName = [NSString stringWithUTF8String:argv[1]];
        const double fontSize = std::atof(argv[2]);
        const int threshold = std::atoi(argv[3]);
        const char* cpPath = argv[4];
        const char* outPath = argv[5];

        CTFontRef primaryFont = CTFontCreateWithName((__bridge CFStringRef)fontName, fontSize, nullptr);
        CTFontRef fallbackFont = CTFontCreateWithName(CFSTR("PingFangHK-Medium"), fontSize, nullptr);
        CTFontRef symbolFont = CTFontCreateWithName(CFSTR("AppleSymbols"), fontSize, nullptr);

        const std::vector<uint32_t> codepoints = LoadCodepoints(cpPath);

        const int lineHeight = static_cast<int>(std::ceil(fontSize)) + (fontSize <= 14.0 ? 2 : 3);
        const int baseline = static_cast<int>(std::round(fontSize * 0.85)) + 1;
        const int canvasW = static_cast<int>(std::ceil(fontSize * 2.0)) + 8;
        const int canvasH = lineHeight + 8;
        const int padX = 2;
        const int padY = 4;

        CGColorSpaceRef graySpace = CGColorSpaceCreateDeviceGray();
        std::vector<uint8_t> canvas(static_cast<size_t>(canvasW * canvasH), 0);

        std::vector<ZFontGlyphRecord> records;
        records.reserve(codepoints.size());
        std::vector<uint8_t> bitmapBlob;
        uint8_t maxWidth = 0;

        for (uint32_t cp : codepoints) {
            UniChar utf16[2] = {};
            CFIndex utf16Len = 0;
            if (cp <= 0xFFFF) {
                utf16[0] = static_cast<UniChar>(cp);
                utf16Len = 1;
            } else {
                uint32_t u = cp - 0x10000;
                utf16[0] = static_cast<UniChar>(0xD800 + (u >> 10));
                utf16[1] = static_cast<UniChar>(0xDC00 + (u & 0x3FF));
                utf16Len = 2;
            }

            CTFontRef useFont = primaryFont;
            CGGlyph glyphs[2] = {};
            bool found = CTFontGetGlyphsForCharacters(useFont, utf16, glyphs, utf16Len);
            if (!found) {
                useFont = fallbackFont;
                found = CTFontGetGlyphsForCharacters(useFont, utf16, glyphs, utf16Len);
            }
            if (!found) {
                useFont = symbolFont;
                found = CTFontGetGlyphsForCharacters(useFont, utf16, glyphs, utf16Len);
            }
            if (!found) {
                CFStringRef str = CFStringCreateWithCharacters(nullptr, utf16, utf16Len);
                CTFontRef cascade = CTFontCreateForString(primaryFont, str, CFRangeMake(0, utf16Len));
                if (cascade) {
                    if (CTFontGetGlyphsForCharacters(cascade, utf16, glyphs, utf16Len)) {
                        useFont = cascade;
                        found = true;
                    }
                }
                CFRelease(str);
                if (!found) {
                    if (cascade) CFRelease(cascade);
                    continue;
                }
                // Release cascade after drawing below.
                std::fill(canvas.begin(), canvas.end(), 0);
                CGContextRef ctx = CGBitmapContextCreate(
                    canvas.data(), canvasW, canvasH, 8, canvasW, graySpace, kCGImageAlphaNone);
                CGContextSetAllowsAntialiasing(ctx, true);
                CGContextSetShouldAntialias(ctx, true);
                CGContextSetShouldSmoothFonts(ctx, false);
                CGContextSetGrayFillColor(ctx, 1.0, 1.0);
                CGPoint pos = CGPointMake(padX, canvasH - padY - baseline);
                CTFontDrawGlyphs(useFont, &glyphs[0], &pos, 1, ctx);
                CGContextRelease(ctx);

                CGSize adv = {};
                CTFontGetAdvancesForGlyphs(useFont, kCTFontOrientationDefault, &glyphs[0], &adv, 1);
                CFRelease(cascade);

                int minX = canvasW, minY = canvasH, maxX = -1, maxY = -1;
                for (int y = 0; y < canvasH; ++y) {
                    for (int x = 0; x < canvasW; ++x) {
                        if (canvas[static_cast<size_t>(y) * canvasW + x] >= threshold) {
                            minX = std::min(minX, x);
                            minY = std::min(minY, y);
                            maxX = std::max(maxX, x);
                            maxY = std::max(maxY, y);
                        }
                    }
                }
                ZFontGlyphRecord rec = {};
                rec.codepoint = cp;
                rec.data_offset = static_cast<uint32_t>(bitmapBlob.size());
                rec.advance = static_cast<uint8_t>(std::clamp<int>(static_cast<int>(std::round(adv.width)), 1, 255));
                if (maxX >= minX && maxY >= minY) {
                    const int gw = maxX - minX + 1;
                    const int gh = maxY - minY + 1;
                    rec.width = static_cast<uint8_t>(gw);
                    rec.height = static_cast<uint8_t>(gh);
                    rec.x_offset = static_cast<int8_t>(std::clamp(minX - padX, -127, 127));
                    rec.y_offset = static_cast<int8_t>(std::clamp(minY - padY, -127, 127));
                    maxWidth = std::max(maxWidth, rec.width);
                    const int stride = (gw + 7) / 8;
                    for (int y = 0; y < gh; ++y) {
                        for (int b = 0; b < stride; ++b) {
                            uint8_t byte = 0;
                            for (int bit = 0; bit < 8; ++bit) {
                                int gx = b * 8 + bit;
                                if (gx < gw &&
                                    canvas[static_cast<size_t>(minY + y) * canvasW + (minX + gx)] >= threshold) {
                                    byte |= static_cast<uint8_t>(1U << (7 - bit));
                                }
                            }
                            bitmapBlob.push_back(byte);
                        }
                    }
                }
                records.push_back(rec);
                continue;
            }

            std::fill(canvas.begin(), canvas.end(), 0);
            CGContextRef ctx = CGBitmapContextCreate(
                canvas.data(), canvasW, canvasH, 8, canvasW, graySpace, kCGImageAlphaNone);
            CGContextSetAllowsAntialiasing(ctx, true);
            CGContextSetShouldAntialias(ctx, true);
            CGContextSetShouldSmoothFonts(ctx, false);
            CGContextSetGrayFillColor(ctx, 1.0, 1.0);
            CGPoint pos = CGPointMake(padX, canvasH - padY - baseline);
            CTFontDrawGlyphs(useFont, &glyphs[0], &pos, 1, ctx);
            CGContextRelease(ctx);

            CGSize adv = {};
            CTFontGetAdvancesForGlyphs(useFont, kCTFontOrientationDefault, &glyphs[0], &adv, 1);

            int minX = canvasW, minY = canvasH, maxX = -1, maxY = -1;
            for (int y = 0; y < canvasH; ++y) {
                for (int x = 0; x < canvasW; ++x) {
                    if (canvas[static_cast<size_t>(y) * canvasW + x] >= threshold) {
                        minX = std::min(minX, x);
                        minY = std::min(minY, y);
                        maxX = std::max(maxX, x);
                        maxY = std::max(maxY, y);
                    }
                }
            }

            ZFontGlyphRecord rec = {};
            rec.codepoint = cp;
            rec.data_offset = static_cast<uint32_t>(bitmapBlob.size());
            int advPx = static_cast<int>(std::round(adv.width));
            if (cp == ' ') {
                advPx = std::max(3, static_cast<int>(std::round(fontSize * 0.35)));
            }
            rec.advance = static_cast<uint8_t>(std::clamp(advPx, 1, 255));
            if (maxX >= minX && maxY >= minY) {
                const int gw = maxX - minX + 1;
                const int gh = maxY - minY + 1;
                rec.width = static_cast<uint8_t>(gw);
                rec.height = static_cast<uint8_t>(gh);
                rec.x_offset = static_cast<int8_t>(std::clamp(minX - padX, -127, 127));
                rec.y_offset = static_cast<int8_t>(std::clamp(minY - padY, -127, 127));
                maxWidth = std::max(maxWidth, rec.width);

                const int stride = (gw + 7) / 8;
                for (int y = 0; y < gh; ++y) {
                    for (int b = 0; b < stride; ++b) {
                        uint8_t byte = 0;
                        for (int bit = 0; bit < 8; ++bit) {
                            const int gx = b * 8 + bit;
                            if (gx < gw &&
                                canvas[static_cast<size_t>(minY + y) * canvasW + (minX + gx)] >= threshold) {
                                byte |= static_cast<uint8_t>(1U << (7 - bit));
                            }
                        }
                        bitmapBlob.push_back(byte);
                    }
                }
            }
            records.push_back(rec);
        }

        CGColorSpaceRelease(graySpace);
        CFRelease(primaryFont);
        CFRelease(fallbackFont);
        CFRelease(symbolFont);

        ZFontHeader hdr = {};
        std::memcpy(hdr.magic, "ZFN1", 4);
        hdr.glyph_count = static_cast<uint16_t>(records.size());
        hdr.line_height = static_cast<uint8_t>(lineHeight);
        hdr.baseline = static_cast<uint8_t>(baseline);
        hdr.max_width = maxWidth;

        FILE* out = std::fopen(outPath, "wb");
        if (!out) {
            std::fprintf(stderr, "Failed to open output: %s\n", outPath);
            return 1;
        }
        std::fwrite(&hdr, sizeof(hdr), 1, out);
        std::fwrite(records.data(), sizeof(ZFontGlyphRecord), records.size(), out);
        std::fwrite(bitmapBlob.data(), 1, bitmapBlob.size(), out);
        std::fclose(out);

        const size_t totalBytes =
            sizeof(hdr) + records.size() * sizeof(ZFontGlyphRecord) + bitmapBlob.size();
        std::printf("Generated %s: %u glyphs, lineH=%u, maxW=%u, size=%zu bytes\n",
                    outPath, hdr.glyph_count, hdr.line_height, hdr.max_width, totalBytes);
    }
    return 0;
}
