#ifndef HK_QRCODE_H_
#define HK_QRCODE_H_

#include <cstdint>

#include "hk_canvas.h"

namespace hk_qr {

// Compact pure-C++ ISO/IEC 18004 QR Code encoder (Byte Mode, ECC Level M,
// Versions 1..4 -> 21x21 up to 33x33 modules, capacity up to 62 UTF-8 bytes).
struct QrMatrix {
    static constexpr int kMaxDim = 33;  // Version 4
    int size = 0;                       // Module width/height (21, 25, 29, or 33)
    uint8_t modules[kMaxDim * kMaxDim] = {};

    bool IsDark(int x, int y) const {
        if (x < 0 || x >= size || y < 0 || y >= size) return false;
        return modules[y * size + x] != 0;
    }
};

// Encode null-terminated UTF-8 string into a Version 1..4 ECC-M QR matrix.
bool EncodeText(const char* text, QrMatrix* out);

// Draw QR code onto HkCanvas with crisp integer module_px and white quiet zone
// (>= quiet_modules around all four sides, ISO spec recommends 4).
// Returns total rendered outer size in pixels (including quiet zone), or 0 on error.
int DrawQrCode(HkCanvas& c, int cx, int cy, const char* text, int module_px,
               int quiet_modules = 4);

}  // namespace hk_qr

#endif  // HK_QRCODE_H_
