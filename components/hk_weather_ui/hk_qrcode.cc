#include "hk_qrcode.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>

namespace hk_qr {

namespace {

// ISO/IEC 18004 Byte Mode, Error Correction Level M (15% recovery),
// Versions 1..4 (single-block for V1..V3, two blocks of 32+18 for V4).
struct QrVersionSpec {
    int version;
    int size;
    int data_codewords;  // Total data codewords across all blocks
    int ec_per_block;    // ECC codewords per block
    int num_blocks;      // Number of RS blocks
    int align_pos;       // Alignment pattern center (0 for V1)
    int max_byte_chars;  // Max byte-mode payload length
};

// Verified against ISO/IEC 18004 Table 7 & Table 9 (ECC Level M):
// V1-M: 26 total = 16 data + 10 EC (1 block), byte capacity 14
// V2-M: 44 total = 28 data + 16 EC (1 block), byte capacity 26
// V3-M: 70 total = 44 data + 26 EC (1 block), byte capacity 42
// V4-M: 100 total = 64 data + 36 EC (2 blocks of 32 data + 18 EC), byte capacity 62
constexpr QrVersionSpec kSpecs[4] = {
    {1, 21, 16, 10, 1, 0,  14},
    {2, 25, 28, 16, 1, 18, 26},
    {3, 29, 44, 26, 1, 22, 42},
    {4, 33, 64, 18, 2, 26, 62},
};

// GF(256) multiplication modulo primitive polynomial x^8 + x^4 + x^3 + x^2 + 1 (0x11D).
uint8_t GfMul(uint8_t x, uint8_t y) {
    uint8_t z = 0;
    for (int i = 7; i >= 0; --i) {
        z = static_cast<uint8_t>((z << 1) ^ ((z >> 7) * 0x1D));
        z ^= static_cast<uint8_t>(((y >> i) & 1U) * x);
    }
    return z;
}

void ComputeRsEcc(const uint8_t* data, int data_len, int ec_len, uint8_t* out_ec) {
    // Build generator polynomial (x - a^0)(x - a^1)...(x - a^(ec_len-1))
    uint8_t gen[32] = {};
    gen[ec_len - 1] = 1;
    uint8_t root = 1;
    for (int i = 0; i < ec_len; ++i) {
        for (int j = 0; j < ec_len; ++j) {
            gen[j] = GfMul(gen[j], root);
            if (j + 1 < ec_len) {
                gen[j] ^= gen[j + 1];
            }
        }
        root = GfMul(root, 0x02);
    }

    std::memset(out_ec, 0, static_cast<size_t>(ec_len));
    for (int i = 0; i < data_len; ++i) {
        const uint8_t factor = static_cast<uint8_t>(data[i] ^ out_ec[0]);
        std::memmove(out_ec, out_ec + 1, static_cast<size_t>(ec_len - 1));
        out_ec[ec_len - 1] = 0;
        for (int j = 0; j < ec_len; ++j) {
            out_ec[j] ^= GfMul(gen[j], factor);
        }
    }
}

class BitWriter {
public:
    explicit BitWriter(uint8_t* buf, int max_bytes) : buf_(buf), max_bytes_(max_bytes) {
        std::memset(buf_, 0, static_cast<size_t>(max_bytes_));
    }

    void AppendBits(uint32_t val, int len) {
        for (int i = len - 1; i >= 0; --i) {
            const int byte_idx = bit_len_ >> 3;
            if (byte_idx < max_bytes_) {
                if ((val >> i) & 1U) {
                    buf_[byte_idx] |= static_cast<uint8_t>(1U << (7 - (bit_len_ & 7)));
                }
            }
            ++bit_len_;
        }
    }

    int bit_len() const { return bit_len_; }

private:
    uint8_t* buf_;
    int max_bytes_;
    int bit_len_ = 0;
};

void SetFunc(uint8_t* mod, uint8_t* is_func, int sz, int x, int y, bool dark) {
    if (x < 0 || x >= sz || y < 0 || y >= sz) return;
    mod[y * sz + x] = dark ? 1 : 0;
    is_func[y * sz + x] = 1;
}

void DrawFinder(uint8_t* mod, uint8_t* is_func, int sz, int cx, int cy) {
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int x = cx + dx;
            const int y = cy + dy;
            if (x < 0 || x >= sz || y < 0 || y >= sz) continue;
            const int dist = std::max(std::abs(dx), std::abs(dy));
            const bool dark = (dist != 2 && dist != 4);
            SetFunc(mod, is_func, sz, x, y, dark);
        }
    }
}

void DrawAlignment(uint8_t* mod, uint8_t* is_func, int sz, int cx, int cy) {
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int dist = std::max(std::abs(dx), std::abs(dy));
            SetFunc(mod, is_func, sz, cx + dx, cy + dy, dist != 1);
        }
    }
}

// Compute 15-bit BCH format info for ECC Level M (format bits = 00) and mask (0..7).
uint16_t FormatBitsEccM(int mask) {
    const uint32_t data = static_cast<uint32_t>((0 << 3) | (mask & 7));  // ECC M = 00
    uint32_t rem = data;
    for (int i = 0; i < 10; ++i) {
        rem = (rem << 1) ^ ((rem >> 9) * 0x537U);
    }
    const uint32_t bits = ((data << 10) | rem) ^ 0x5412U;
    return static_cast<uint16_t>(bits);
}

void WriteFormatBits(uint8_t* mod, uint8_t* is_func, int sz, int mask) {
    const uint16_t bits = FormatBitsEccM(mask);
    // First copy around top-left finder
    for (int i = 0; i <= 5; ++i) {
        SetFunc(mod, is_func, sz, 8, i, ((bits >> i) & 1U) != 0);
    }
    SetFunc(mod, is_func, sz, 8, 7, ((bits >> 6) & 1U) != 0);
    SetFunc(mod, is_func, sz, 8, 8, ((bits >> 7) & 1U) != 0);
    SetFunc(mod, is_func, sz, 7, 8, ((bits >> 8) & 1U) != 0);
    for (int i = 9; i < 15; ++i) {
        SetFunc(mod, is_func, sz, 14 - i, 8, ((bits >> i) & 1U) != 0);
    }
    // Second copy along top-right & bottom-left finders
    for (int i = 0; i < 8; ++i) {
        SetFunc(mod, is_func, sz, sz - 1 - i, 8, ((bits >> i) & 1U) != 0);
    }
    for (int i = 8; i < 15; ++i) {
        SetFunc(mod, is_func, sz, 8, sz - 15 + i, ((bits >> i) & 1U) != 0);
    }
    // Fixed dark module at (8, sz - 8)
    SetFunc(mod, is_func, sz, 8, sz - 8, true);
}

bool MaskCond(int mask, int x, int y) {
    switch (mask) {
        case 0: return ((x + y) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((x + y) % 3) == 0;
        case 4: return (((y / 2) + (x / 3)) % 2) == 0;
        case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
        case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
        case 7: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
        default: return false;
    }
}

void ApplyMask(uint8_t* mod, const uint8_t* is_func, int sz, int mask) {
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            if (!is_func[y * sz + x] && MaskCond(mask, x, y)) {
                mod[y * sz + x] ^= 1U;
            }
        }
    }
}

int PenaltyScore(const uint8_t* mod, int sz) {
    int score = 0;
    // Rule 1: Adjacent runs >= 5 in rows and cols
    for (int y = 0; y < sz; ++y) {
        int run_len = 1;
        uint8_t run_col = mod[y * sz];
        for (int x = 1; x < sz; ++x) {
            const uint8_t v = mod[y * sz + x];
            if (v == run_col) {
                ++run_len;
                if (run_len == 5) score += 3;
                else if (run_len > 5) score += 1;
            } else {
                run_col = v;
                run_len = 1;
            }
        }
    }
    for (int x = 0; x < sz; ++x) {
        int run_len = 1;
        uint8_t run_col = mod[x];
        for (int y = 1; y < sz; ++y) {
            const uint8_t v = mod[y * sz + x];
            if (v == run_col) {
                ++run_len;
                if (run_len == 5) score += 3;
                else if (run_len > 5) score += 1;
            } else {
                run_col = v;
                run_len = 1;
            }
        }
    }
    // Rule 2: 2x2 solid blocks
    for (int y = 0; y + 1 < sz; ++y) {
        for (int x = 0; x + 1 < sz; ++x) {
            const uint8_t v = mod[y * sz + x];
            if (v == mod[y * sz + x + 1] && v == mod[(y + 1) * sz + x] &&
                v == mod[(y + 1) * sz + x + 1]) {
                score += 3;
            }
        }
    }
    // Rule 4: Dark balance deviation from 50%
    int dark = 0;
    for (int i = 0; i < sz * sz; ++i) dark += (mod[i] != 0);
    const int total = sz * sz;
    const int k = std::abs(dark * 20 - total * 10) / total;
    score += k * 10;
    return score;
}

}  // namespace

bool EncodeText(const char* text, QrMatrix* out) {
    if (!text || !out) return false;
    const size_t len = std::strlen(text);
    const QrVersionSpec* spec = nullptr;
    for (const auto& s : kSpecs) {
        if (static_cast<int>(len) <= s.max_byte_chars) {
            spec = &s;
            break;
        }
    }
    if (!spec) return false;

    // 1. Encode Byte Mode bitstream: [0100][8-bit len][payload bytes][terminator][pad]
    std::array<uint8_t, 64> data_cw = {};
    BitWriter bw(data_cw.data(), spec->data_codewords);
    bw.AppendBits(0x4U, 4);  // Byte mode indicator
    bw.AppendBits(static_cast<uint32_t>(len), 8);
    for (size_t i = 0; i < len; ++i) {
        bw.AppendBits(static_cast<uint8_t>(text[i]), 8);
    }
    const int cap_bits = spec->data_codewords * 8;
    const int term_bits = std::min(4, cap_bits - bw.bit_len());
    bw.AppendBits(0, term_bits);
    const int pad_zero_bits = (8 - (bw.bit_len() & 7)) & 7;
    bw.AppendBits(0, pad_zero_bits);

    int pad_idx = 0;
    while (bw.bit_len() < cap_bits) {
        bw.AppendBits((pad_idx & 1) == 0 ? 0xECU : 0x11U, 8);
        ++pad_idx;
    }

    // 2. Compute Reed-Solomon ECC per block and interleave codewords
    const int block_data = spec->data_codewords / spec->num_blocks;
    std::array<std::array<uint8_t, 32>, 2> ec_blocks = {};
    for (int b = 0; b < spec->num_blocks; ++b) {
        ComputeRsEcc(data_cw.data() + b * block_data, block_data,
                     spec->ec_per_block, ec_blocks[b].data());
    }

    std::array<uint8_t, 128> final_cw = {};
    int out_pos = 0;
    for (int i = 0; i < block_data; ++i) {
        for (int b = 0; b < spec->num_blocks; ++b) {
            final_cw[out_pos++] = data_cw[b * block_data + i];
        }
    }
    for (int i = 0; i < spec->ec_per_block; ++i) {
        for (int b = 0; b < spec->num_blocks; ++b) {
            final_cw[out_pos++] = ec_blocks[b][i];
        }
    }
    const int total_cw = out_pos;

    // 3. Lay out function patterns on matrix
    const int sz = spec->size;
    out->size = sz;
    std::memset(out->modules, 0, sizeof(out->modules));
    std::vector<uint8_t> is_func_vec(QrMatrix::kMaxDim * QrMatrix::kMaxDim, 0);
    uint8_t* is_func = is_func_vec.data();

    // Timing patterns
    for (int i = 0; i < sz; ++i) {
        SetFunc(out->modules, is_func, sz, 6, i, (i & 1) == 0);
        SetFunc(out->modules, is_func, sz, i, 6, (i & 1) == 0);
    }
    // 3 Finder patterns + separators
    DrawFinder(out->modules, is_func, sz, 3, 3);
    DrawFinder(out->modules, is_func, sz, sz - 4, 3);
    DrawFinder(out->modules, is_func, sz, 3, sz - 4);
    // Alignment pattern (Versions 2..4 have 1 center at (align_pos, align_pos))
    if (spec->align_pos > 0) {
        DrawAlignment(out->modules, is_func, sz, spec->align_pos, spec->align_pos);
    }
    // Reserve format info cells (actual bits written after best mask selection)
    WriteFormatBits(out->modules, is_func, sz, 0);

    // 4. Zig-zag place final codewords
    int bit_idx = 0;
    const int total_bits = total_cw * 8;
    for (int right = sz - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;  // Skip vertical timing column
        for (int vert = 0; vert < sz; ++vert) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = (((right + 1) & 2) == 0);
                const int y = upward ? (sz - 1 - vert) : vert;
                if (!is_func[y * sz + x]) {
                    bool dark = false;
                    if (bit_idx < total_bits) {
                        dark = ((final_cw[bit_idx >> 3] >> (7 - (bit_idx & 7))) & 1U) != 0;
                    }
                    out->modules[y * sz + x] = dark ? 1 : 0;
                    ++bit_idx;
                }
            }
        }
    }

    // 5. Evaluate all 8 masks and apply the lowest-penalty mask
    int best_mask = 0;
    int best_score = 1000000000;
    for (int m = 0; m < 8; ++m) {
        ApplyMask(out->modules, is_func, sz, m);
        WriteFormatBits(out->modules, is_func, sz, m);
        const int s = PenaltyScore(out->modules, sz);
        if (s < best_score) {
            best_score = s;
            best_mask = m;
        }
        ApplyMask(out->modules, is_func, sz, m);  // Revert
    }
    ApplyMask(out->modules, is_func, sz, best_mask);
    WriteFormatBits(out->modules, is_func, sz, best_mask);
    return true;
}

int DrawQrCode(HkCanvas& c, int cx, int cy, const char* text, int module_px,
               int quiet_modules) {
    auto qr_ptr = std::make_unique<QrMatrix>();
    if (!EncodeText(text, qr_ptr.get()) || module_px <= 0) return 0;
    const QrMatrix& qr = *qr_ptr;

    const int qm = std::max(2, quiet_modules);
    const int inner_px = qr.size * module_px;
    const int total_px = (qr.size + qm * 2) * module_px;
    const int ox = cx - total_px / 2;
    const int oy = cy - total_px / 2;

    // Pure white quiet zone required by ISO/IEC 18004 for reliable camera lock
    c.FillRect(ox, oy, total_px, total_px, false);

    const int mx0 = ox + qm * module_px;
    const int my0 = oy + qm * module_px;
    for (int y = 0; y < qr.size; ++y) {
        for (int x = 0; x < qr.size; ++x) {
            if (qr.IsDark(x, y)) {
                c.FillRect(mx0 + x * module_px, my0 + y * module_px,
                           module_px, module_px, true);
            }
        }
    }
    (void)inner_px;
    return total_px;
}

}  // namespace hk_qr
