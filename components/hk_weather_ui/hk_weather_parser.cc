#include "hk_weather_parser.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "hk_map_data.h"

namespace hk_weather {

namespace {

// Lightweight zero-exception, RAII JSON parser (UTF-8 + \uXXXX surrogate support).
struct JsonVal {
    enum class Type : uint8_t {
        kNull,
        kBool,
        kNumber,
        kString,
        kArray,
        kObject,
    };

    Type type = Type::kNull;
    bool bval = false;
    double nval = 0.0;
    std::string sval;
    std::vector<JsonVal> arr;
    std::vector<std::pair<std::string, JsonVal>> obj;

    bool IsObject() const { return type == Type::kObject; }
    bool IsArray() const { return type == Type::kArray; }
    bool IsString() const { return type == Type::kString; }
    bool IsNumber() const { return type == Type::kNumber; }
    bool IsBool() const { return type == Type::kBool; }

    const JsonVal* Find(const char* key) const {
        if (type != Type::kObject) return nullptr;
        for (const auto& kv : obj) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    std::string AsString(const std::string& fallback = "") const {
        if (type == Type::kString) return sval;
        return fallback;
    }

    int AsInt(int fallback = 0) const {
        if (type == Type::kNumber) return static_cast<int>(std::lround(nval));
        if (type == Type::kString && !sval.empty()) {
            char* end = nullptr;
            long v = std::strtol(sval.c_str(), &end, 10);
            if (end != sval.c_str()) return static_cast<int>(v);
        }
        return fallback;
    }

    double AsDouble(double fallback = 0.0) const {
        if (type == Type::kNumber) return nval;
        if (type == Type::kString && !sval.empty()) {
            char* end = nullptr;
            double v = std::strtod(sval.c_str(), &end);
            if (end != sval.c_str()) return v;
        }
        return fallback;
    }

    bool AsBool(bool fallback = false) const {
        if (type == Type::kBool) return bval;
        if (type == Type::kString) {
            if (sval == "true" || sval == "TRUE" || sval == "1") return true;
            if (sval == "false" || sval == "FALSE" || sval == "0") return false;
        }
        return fallback;
    }
};

void AppendUtf8(std::string* out, uint32_t cp) {
    if (cp < 0x80) {
        out->push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src.c_str()), len_(src.size()) {}

    bool Parse(JsonVal* out) {
        if (!out) return false;
        // Skip optional UTF-8 BOM
        if (len_ >= 3 && static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB &&
            static_cast<unsigned char>(s_[2]) == 0xBF) {
            pos_ = 3;
        }
        SkipWs();
        if (!ParseValue(out, 0)) return false;
        return true;
    }

private:
    static constexpr int kMaxDepth = 32;

    void SkipWs() {
        while (pos_ < len_ &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n')) {
            ++pos_;
        }
    }

    bool ParseHex4(uint32_t* out) {
        if (pos_ + 4 > len_) return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        *out = v;
        return true;
    }

    bool ParseString(std::string* out) {
        if (pos_ >= len_ || s_[pos_] != '"') return false;
        ++pos_;
        out->clear();
        while (pos_ < len_) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= len_) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out->push_back('"'); break;
                    case '\\': out->push_back('\\'); break;
                    case '/': out->push_back('/'); break;
                    case 'b': out->push_back('\b'); break;
                    case 'f': out->push_back('\f'); break;
                    case 'n': out->push_back('\n'); break;
                    case 'r': out->push_back('\r'); break;
                    case 't': out->push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(&cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= len_ &&
                            s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!ParseHex4(&low)) return false;
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default:
                        out->push_back(esc);
                        break;
                }
            } else {
                out->push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(double* out) {
        const size_t start = pos_;
        if (pos_ < len_ && s_[pos_] == '-') ++pos_;
        while (pos_ < len_ && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < len_ && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < len_ && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < len_ && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < len_ && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < len_ && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ == start) return false;
        std::string tmp(s_ + start, pos_ - start);
        char* end = nullptr;
        *out = std::strtod(tmp.c_str(), &end);
        return end != tmp.c_str();
    }

    bool ParseValue(JsonVal* out, int depth) {
        if (depth > kMaxDepth) return false;
        SkipWs();
        if (pos_ >= len_) return false;

        const char c = s_[pos_];
        if (c == '"') {
            out->type = JsonVal::Type::kString;
            return ParseString(&out->sval);
        }
        if (c == '{') {
            out->type = JsonVal::Type::kObject;
            ++pos_;
            SkipWs();
            if (pos_ < len_ && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (pos_ < len_) {
                SkipWs();
                std::string key;
                if (!ParseString(&key)) return false;
                SkipWs();
                if (pos_ >= len_ || s_[pos_] != ':') return false;
                ++pos_;
                JsonVal val;
                if (!ParseValue(&val, depth + 1)) return false;
                out->obj.emplace_back(std::move(key), std::move(val));
                SkipWs();
                if (pos_ >= len_) return false;
                if (s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (s_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == '[') {
            out->type = JsonVal::Type::kArray;
            ++pos_;
            SkipWs();
            if (pos_ < len_ && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (pos_ < len_) {
                JsonVal elem;
                if (!ParseValue(&elem, depth + 1)) return false;
                out->arr.push_back(std::move(elem));
                SkipWs();
                if (pos_ >= len_) return false;
                if (s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (s_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == 't' && pos_ + 4 <= len_ && std::memcmp(s_ + pos_, "true", 4) == 0) {
            out->type = JsonVal::Type::kBool;
            out->bval = true;
            pos_ += 4;
            return true;
        }
        if (c == 'f' && pos_ + 5 <= len_ && std::memcmp(s_ + pos_, "false", 5) == 0) {
            out->type = JsonVal::Type::kBool;
            out->bval = false;
            pos_ += 5;
            return true;
        }
        if (c == 'n' && pos_ + 4 <= len_ && std::memcmp(s_ + pos_, "null", 4) == 0) {
            out->type = JsonVal::Type::kNull;
            pos_ += 4;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            out->type = JsonVal::Type::kNumber;
            return ParseNumber(&out->nval);
        }
        return false;
    }

    const char* s_;
    size_t len_;
    size_t pos_ = 0;
};

void CollectStringOrArray(const JsonVal* val, std::vector<std::string>* out) {
    if (!val || !out) return;
    if (val->IsString()) {
        if (!val->sval.empty()) out->push_back(val->sval);
    } else if (val->IsArray()) {
        for (const auto& item : val->arr) {
            if (item.IsString() && !item.sval.empty()) {
                out->push_back(item.sval);
            }
        }
    }
}

bool IsMostlyAscii(const std::string& s) {
    if (s.empty()) return false;
    size_t ascii = 0;
    for (unsigned char ch : s) {
        if (ch < 0x80) ++ascii;
    }
    return ascii * 4 >= s.size() * 3;
}

std::string ToLowerAscii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char ch : s) {
        if (ch >= 'A' && ch <= 'Z') {
            out.push_back(static_cast<char>(ch - 'A' + 'a'));
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    return out;
}

bool ContainsICase(const std::string& haystack_lower, const char* needle_lower) {
    if (!needle_lower || needle_lower[0] == '\0') return false;
    return haystack_lower.find(needle_lower) != std::string::npos;
}

bool StationNameEquals(const std::string& a, const char* b) {
    if (!b || b[0] == '\0') return false;
    if (a == b) return true;
    // Case-insensitive & apostrophe-tolerant comparison for EN station names (e.g. "King's Park")
    size_t i = 0;
    size_t j = 0;
    const size_t n = a.size();
    const size_t m = std::strlen(b);
    while (i < n || j < m) {
        while (i < n && (a[i] == '\'' || a[i] == '`')) ++i;
        while (j < m && (b[j] == '\'' || b[j] == '`')) ++j;
        if (i >= n || j >= m) return i >= n && j >= m;
        unsigned char ca = static_cast<unsigned char>(a[i++]);
        unsigned char cb = static_cast<unsigned char>(b[j++]);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

std::string ShortenWeek(const std::string& week) {
    if (week.find("一") != std::string::npos) return "週一";
    if (week.find("二") != std::string::npos) return "週二";
    if (week.find("三") != std::string::npos) return "週三";
    if (week.find("四") != std::string::npos) return "週四";
    if (week.find("五") != std::string::npos) return "週五";
    if (week.find("六") != std::string::npos) return "週六";
    if (week.find("日") != std::string::npos) return "週日";
    const std::string low = ToLowerAscii(week);
    if (low.rfind("mon", 0) == 0) return "Mon";
    if (low.rfind("tue", 0) == 0) return "Tue";
    if (low.rfind("wed", 0) == 0) return "Wed";
    if (low.rfind("thu", 0) == 0) return "Thu";
    if (low.rfind("fri", 0) == 0) return "Fri";
    if (low.rfind("sat", 0) == 0) return "Sat";
    if (low.rfind("sun", 0) == 0) return "Sun";
    return week;
}

std::string BuildCompactForecastSummary(const std::string& weather, int icon) {
    if (IsMostlyAscii(weather)) {
        // Produce crisp concise English phrase (~10-16 chars) for 128px forecast cards.
        const std::string low = ToLowerAscii(weather);
        if (ContainsICase(low, "squally thunderstorm")) return "Squally T-Storm";
        if (ContainsICase(low, "thunderstorm")) return "Thunderstorms";
        if (ContainsICase(low, "heavy rain") || ContainsICase(low, "heavy shower")) return "Heavy Rain";
        if (ContainsICase(low, "shower")) {
            if (ContainsICase(low, "sunny")) return "Sunny & Showers";
            return "Cloudy & Showers";
        }
        if (ContainsICase(low, "light rain") || ContainsICase(low, "rain patch")) {
            if (ContainsICase(low, "sunny")) return "Sunny & Lt Rain";
            return "Light Rain";
        }
        if (ContainsICase(low, "rain")) return "Rain";
        if (ContainsICase(low, "mist") && ContainsICase(low, "sunny")) return "Sunny & Mist";
        if (ContainsICase(low, "sunny period")) return "Sunny Periods";
        if (ContainsICase(low, "sunny interval")) return "Sunny Intervals";
        if (ContainsICase(low, "mainly fine")) return "Mainly Fine";
        if (ContainsICase(low, "fine") || ContainsICase(low, "sunny")) return "Sunny & Fine";
        if (ContainsICase(low, "mainly cloudy")) return "Mainly Cloudy";
        if (ContainsICase(low, "overcast")) return "Overcast";
        if (ContainsICase(low, "cloudy")) return "Cloudy";
        switch (icon) {
            case 50: return "Sunny";
            case 51: return "Sunny Periods";
            case 52: return "Sunny Intervals";
            case 53:
            case 54: return "Sunny & Showers";
            case 60: return "Cloudy";
            case 61: return "Overcast";
            case 62: return "Light Rain";
            case 63: return "Rain";
            case 64: return "Heavy Rain";
            case 65: return "Thunderstorms";
            default: break;
        }
        const size_t dot = weather.find('.');
        if (dot != std::string::npos && dot > 0) return weather.substr(0, dot);
        return weather;
    }

    // Produce an informative short TC phrase (~4-7 chars) for 128px forecast cards.
    if (weather.find("狂風雷暴") != std::string::npos) return "狂風雷暴";
    if (weather.find("雷暴") != std::string::npos) return "多雲有雷暴";
    if (weather.find("大雨") != std::string::npos) return "間中有大雨";
    if (weather.find("驟雨") != std::string::npos) {
        if (weather.find("陽光") != std::string::npos) return "陽光有驟雨";
        return "多雲有驟雨";
    }
    if (weather.find("微雨") != std::string::npos) {
        if (weather.find("陽光") != std::string::npos) return "陽光有微雨";
        return "多雲有微雨";
    }
    if (weather.find("幾陣雨") != std::string::npos ||
        weather.find("一兩陣雨") != std::string::npos) {
        if (weather.find("陽光") != std::string::npos) return "陽光幾陣雨";
        return "多雲幾陣雨";
    }
    if (weather.find("有雨") != std::string::npos) return "多雲有雨";
    if (weather.find("薄霧") != std::string::npos && weather.find("陽光") != std::string::npos) {
        return "陽光有薄霧";
    }
    if (weather.find("部分時間有陽光") != std::string::npos) return "部分有陽光";
    if (weather.find("短暫時間有陽光") != std::string::npos) return "短暫有陽光";
    if (weather.find("大致天晴") != std::string::npos) return "大致天晴";
    if (weather.find("天晴") != std::string::npos) return "天晴朗";
    if (weather.find("大致多雲") != std::string::npos) return "大致多雲";
    if (weather.find("密雲") != std::string::npos) return "密雲";

    switch (icon) {
        case 50: return "天晴";
        case 51: return "部分有陽光";
        case 52: return "短暫有陽光";
        case 53:
        case 54: return "陽光有驟雨";
        case 60: return "多雲";
        case 61: return "密雲";
        case 62: return "微雨";
        case 63: return "有雨";
        case 64: return "大雨";
        case 65: return "雷暴";
        default: break;
    }
    // Truncate at first Chinese period or comma
    const size_t dot = weather.find("。");
    if (dot != std::string::npos && dot > 0) {
        return weather.substr(0, dot);
    }
    return weather;
}

int WarningSeverityRank(const HkWarningItem& w) {
    if (w.key == "WTCSGNL" || w.code.rfind("TC", 0) == 0) return 100;
    if (w.key == "WRAIN" || w.code.rfind("WRAIN", 0) == 0) return 90;
    if (w.key == "WTMW" || w.code == "WTMW") return 85;
    if (w.key == "WFNTSA" || w.code == "WFNTSA") return 80;
    if (w.key == "WL" || w.code == "WL") return 75;
    if (w.key == "WTS" || w.code == "WTS") return 70;
    if (w.key == "WMSGNL" || w.code == "WMSGNL") return 60;
    if (w.key == "WHOT" || w.key == "WCOLD" || w.key == "WFROST") return 50;
    if (w.key == "WFIRE" || w.code.rfind("WFIRE", 0) == 0) return 40;
    return 10;
}

void MarkRegionText(const std::string& text, bool set_thunder, bool set_heavy_rain,
                    bool set_lightning, HkWeatherData* data) {
    if (text.empty() || !data) return;

    auto apply = [&](int d) {
        if (d < 0 || d >= kHkDistrictCount) return;
        if (set_thunder) data->districts[d].thunder_affected = true;
        if (set_heavy_rain) data->districts[d].heavy_rain_advisory = true;
        if (set_lightning) data->districts[d].lightning_occur = true;
    };

    const std::string low = ToLowerAscii(text);
    bool matched_any = false;

    // Match specific district names first (both TC and EN).
    for (int i = 0; i < kHkDistrictCount; ++i) {
        const auto& m = GetHkDistrictMeta(i);
        const std::string en_low = ToLowerAscii(m.en_name);
        if (text.find(m.hko_name) != std::string::npos ||
            text.find(m.alt_name) != std::string::npos ||
            (!en_low.empty() && low.find(en_low) != std::string::npos)) {
            apply(i);
            matched_any = true;
        }
    }
    if (ContainsICase(low, "central and western")) {
        apply(static_cast<int>(HkDistrictId::kCentralWestern));
        matched_any = true;
    }

    // Match HKO broader regional phrases (both TC and EN).
    if (text.find("香港廣泛地區") != std::string::npos ||
        text.find("全港") != std::string::npos ||
        text.find("預料香港有雷暴") != std::string::npos ||
        text.find("香港有局部地區雷暴") != std::string::npos ||
        text.find("香港有幾陣狂風雷暴") != std::string::npos ||
        ContainsICase(low, "widespread") ||
        ContainsICase(low, "over hong kong") ||
        ContainsICase(low, "across hong kong") ||
        ContainsICase(low, "territory")) {
        for (int i = 0; i < kHkDistrictCount; ++i) apply(i);
        matched_any = true;
    }
    if (text.find("港島") != std::string::npos || text.find("香港島") != std::string::npos ||
        ContainsICase(low, "hong kong island")) {
        for (int i = 0; i <= 3; ++i) apply(i);
        matched_any = true;
    }
    if (text.find("九龍") != std::string::npos || ContainsICase(low, "kowloon")) {
        for (int i = 4; i <= 8; ++i) apply(i);
        matched_any = true;
    }
    if (text.find("新界東") != std::string::npos ||
        ContainsICase(low, "eastern new territories") ||
        ContainsICase(low, "new territories east")) {
        apply(static_cast<int>(HkDistrictId::kNorth));
        apply(static_cast<int>(HkDistrictId::kTaiPo));
        apply(static_cast<int>(HkDistrictId::kShaTin));
        apply(static_cast<int>(HkDistrictId::kSaiKung));
        matched_any = true;
    }
    if (text.find("新界西") != std::string::npos ||
        ContainsICase(low, "western new territories") ||
        ContainsICase(low, "new territories west")) {
        apply(static_cast<int>(HkDistrictId::kKwaiTsing));
        apply(static_cast<int>(HkDistrictId::kTsuenWan));
        apply(static_cast<int>(HkDistrictId::kTuenMun));
        apply(static_cast<int>(HkDistrictId::kYuenLong));
        matched_any = true;
    }
    if (text.find("新界北") != std::string::npos ||
        ContainsICase(low, "northern new territories") ||
        ContainsICase(low, "new territories north")) {
        apply(static_cast<int>(HkDistrictId::kNorth));
        apply(static_cast<int>(HkDistrictId::kYuenLong));
        matched_any = true;
    }
    if (text.find("大嶼山") != std::string::npos || text.find("離島") != std::string::npos ||
        text.find("長洲") != std::string::npos || text.find("南丫") != std::string::npos ||
        ContainsICase(low, "lantau") || ContainsICase(low, "cheung chau") ||
        ContainsICase(low, "lamma") || ContainsICase(low, "islands")) {
        apply(static_cast<int>(HkDistrictId::kIslands));
        matched_any = true;
    }
    if (!matched_any && (text.find("新界") != std::string::npos ||
                         ContainsICase(low, "new territories"))) {
        for (int i = 9; i <= 16; ++i) apply(i);
    }
}

}  // namespace

std::string WarningShortLabel(const std::string& key, const std::string& code,
                              const std::string& name, HkLanguage lang) {
    if (lang == HkLanguage::kEn) {
        if (code == "WRAINA") return "Amber Rain";
        if (code == "WRAINR") return "Red Rain";
        if (code == "WRAINB") return "Black Rain";
        if (key == "WRAIN") return "Rainstorm";
        if (key == "WTS" || code == "WTS") return "T-Storm";
        if (key == "WFNTSA" || code == "WFNTSA") return "NT Flood";
        if (key == "WL" || code == "WL") return "Landslip";
        if (key == "WMSGNL" || code == "WMSGNL") return "Monsoon";
        if (key == "WHOT" || code == "WHOT") return "Very Hot";
        if (key == "WCOLD" || code == "WCOLD") return "Cold Wx";
        if (key == "WFROST" || code == "WFROST") return "Frost";
        if (key == "WTMW" || code == "WTMW") return "Tsunami";
        if (code == "WFIREY") return "Yellow Fire";
        if (code == "WFIRER") return "Red Fire";
        if (code == "TC1") return "T1 Standby";
        if (code == "TC3") return "T3 Strong";
        if (code == "TC8NE") return "T8 NE";
        if (code == "TC8SE") return "T8 SE";
        if (code == "TC8NW") return "T8 NW";
        if (code == "TC8SW") return "T8 SW";
        if (code == "TC9") return "T9 Gale";
        if (code == "TC10") return "T10 Hurr.";
        if (!name.empty() && IsMostlyAscii(name)) return name;
        return key;
    }

    if (code == "WRAINA") return "黃色暴雨";
    if (code == "WRAINR") return "紅色暴雨";
    if (code == "WRAINB") return "黑色暴雨";
    if (key == "WRAIN") return "暴雨警告";
    if (key == "WTS" || code == "WTS") return "雷暴警告";
    if (key == "WFNTSA" || code == "WFNTSA") return "新界北水浸";
    if (key == "WL" || code == "WL") return "山泥傾瀉";
    if (key == "WMSGNL" || code == "WMSGNL") return "強烈季候風";
    if (key == "WHOT" || code == "WHOT") return "酷熱天氣";
    if (key == "WCOLD" || code == "WCOLD") return "寒冷天氣";
    if (key == "WFROST" || code == "WFROST") return "霜凍警告";
    if (key == "WTMW" || code == "WTMW") return "海嘯警告";
    if (code == "WFIREY") return "黃色火災";
    if (code == "WFIRER") return "紅色火災";
    if (code == "TC1") return "一號戒備";
    if (code == "TC3") return "三號強風";
    if (code == "TC8NE") return "八號東北";
    if (code == "TC8SE") return "八號東南";
    if (code == "TC8NW") return "八號西北";
    if (code == "TC8SW") return "八號西南";
    if (code == "TC9") return "九號烈風";
    if (code == "TC10") return "十號颶風";
    if (!name.empty()) return name;
    return key;
}

std::string ExtractIsoHHMM(const std::string& iso) {
    const size_t t = iso.find('T');
    if (t != std::string::npos && t + 5 < iso.size()) {
        return iso.substr(t + 1, 5);
    }
    if (iso.size() >= 16 && iso[10] == ' ') {
        return iso.substr(11, 5);
    }
    return "";
}

std::string ExtractIsoMMDD(const std::string& iso) {
    if (iso.size() >= 10 && iso[4] == '-' && iso[7] == '-') {
        return iso.substr(5, 2) + "/" + iso.substr(8, 2);
    }
    return "";
}

bool ParseRhrreadJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    // Reset rhrread-owned fields
    out->districts = {};
    out->lightning_regions.clear();
    out->rhrread_warnings.clear();
    out->tc_messages.clear();
    out->uv_valid = false;
    out->uv_desc.clear();
    out->humidity_valid = false;
    out->rainfall_window.clear();
    out->lightning_window.clear();

    if (const JsonVal* upd = root.Find("updateTime")) {
        const std::string iso = upd->AsString();
        out->rhrread_update_time = ExtractIsoHHMM(iso);
        out->rhrread_update_date = ExtractIsoMMDD(iso);
        if (iso.size() >= 10 && iso[4] == '-' && iso[7] == '-') {
            const int y = std::atoi(iso.substr(0, 4).c_str());
            const int m = std::atoi(iso.substr(5, 2).c_str());
            const int d = std::atoi(iso.substr(8, 2).c_str());
            if (y >= 2000 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
                out->rhrread_year = y;
                out->rhrread_month = m;
                out->rhrread_day = d;
            }
        }
    }

    if (const JsonVal* icons = root.Find("icon"); icons && icons->IsArray() && !icons->arr.empty()) {
        out->primary_icon = icons->arr[0].AsInt(50);
        out->secondary_icon = icons->arr.size() > 1 ? icons->arr[1].AsInt(0) : 0;
    }

    // Parse all station temperatures into lookup list
    std::vector<std::pair<std::string, int>> stations;
    if (const JsonVal* tempObj = root.Find("temperature"); tempObj && tempObj->IsObject()) {
        if (const JsonVal* dataArr = tempObj->Find("data"); dataArr && dataArr->IsArray()) {
            for (const auto& entry : dataArr->arr) {
                const JsonVal* place = entry.Find("place");
                const JsonVal* val = entry.Find("value");
                if (place && val && place->IsString() && (val->IsNumber() || val->IsString())) {
                    stations.emplace_back(place->sval, val->AsInt());
                }
            }
        }
    }

    auto findStation = [&](const char* tc_name, const char* en_name,
                           int* temp_out, std::string* matched_name) -> bool {
        for (const auto& st : stations) {
            if (StationNameEquals(st.first, tc_name) || StationNameEquals(st.first, en_name)) {
                *temp_out = st.second;
                *matched_name = st.first;
                return true;
            }
        }
        return false;
    };

    for (int i = 0; i < kHkDistrictCount; ++i) {
        const HkDistrictMeta& m = GetHkDistrictMeta(i);
        int t = 0;
        std::string matched;
        if (findStation(m.temp_station_1, m.en_station_1, &t, &matched)) {
            out->districts[i].temp_valid = true;
            out->districts[i].temp_c = t;
            out->districts[i].temp_station = std::move(matched);
        } else if (findStation(m.temp_station_2, m.en_station_2, &t, &matched)) {
            out->districts[i].temp_valid = true;
            out->districts[i].temp_c = t;
            out->districts[i].temp_station = std::move(matched);
        } else if (findStation(m.temp_station_3, m.en_station_3, &t, &matched)) {
            out->districts[i].temp_valid = true;
            out->districts[i].temp_c = t;
            out->districts[i].temp_station = std::move(matched);
        } else if (!stations.empty()) {
            out->districts[i].temp_valid = true;
            out->districts[i].temp_c = stations[0].second;
            out->districts[i].temp_station = stations[0].first;
        }
    }

    // Parse 18-district 60-minute rainfall
    if (const JsonVal* rfObj = root.Find("rainfall"); rfObj && rfObj->IsObject()) {
        const std::string st = rfObj->Find("startTime")
                                   ? ExtractIsoHHMM(rfObj->Find("startTime")->AsString())
                                   : "";
        const std::string et = rfObj->Find("endTime")
                                   ? ExtractIsoHHMM(rfObj->Find("endTime")->AsString())
                                   : "";
        if (!st.empty() && !et.empty()) {
            out->rainfall_window = st + "-" + et;
        }
        if (const JsonVal* dataArr = rfObj->Find("data"); dataArr && dataArr->IsArray()) {
            for (const auto& entry : dataArr->arr) {
                const JsonVal* place = entry.Find("place");
                if (!place || !place->IsString()) continue;
                const int idx = FindHkDistrictByName(place->sval.c_str());
                if (idx < 0) continue;

                auto& dw = out->districts[idx];
                dw.rain_valid = true;
                if (const JsonVal* mx = entry.Find("max")) {
                    dw.rain_max_mm = mx->AsInt(0);
                }
                if (const JsonVal* mn = entry.Find("min")) {
                    dw.rain_has_min = true;
                    dw.rain_min_mm = mn->AsInt(0);
                }
                if (const JsonVal* mainFlag = entry.Find("main")) {
                    dw.rain_maintenance = (mainFlag->AsString() == "TRUE");
                }
            }
        }
    }

    // Parse humidity
    if (const JsonVal* humObj = root.Find("humidity"); humObj && humObj->IsObject()) {
        if (const JsonVal* dataArr = humObj->Find("data"); dataArr && dataArr->IsArray() && !dataArr->arr.empty()) {
            if (const JsonVal* v = dataArr->arr[0].Find("value")) {
                out->humidity_valid = true;
                out->humidity_percent = v->AsInt(0);
            }
        }
    }

    // Parse UV index (note: HKO returns "" at night)
    if (const JsonVal* uvObj = root.Find("uvindex"); uvObj && uvObj->IsObject()) {
        if (const JsonVal* dataArr = uvObj->Find("data"); dataArr && dataArr->IsArray() && !dataArr->arr.empty()) {
            const auto& first = dataArr->arr[0];
            if (const JsonVal* v = first.Find("value")) {
                out->uv_valid = true;
                out->uv_value = static_cast<float>(v->AsDouble(0.0));
            }
            if (const JsonVal* d = first.Find("desc")) {
                out->uv_desc = d->AsString();
            }
        }
    }

    // Parse lightning (supports both {startTime, endTime, data:[...]} and [...])
    if (const JsonVal* lt = root.Find("lightning")) {
        const JsonVal* arr = nullptr;
        if (lt->IsObject()) {
            const std::string st = lt->Find("startTime")
                                       ? ExtractIsoHHMM(lt->Find("startTime")->AsString())
                                       : "";
            const std::string et = lt->Find("endTime")
                                       ? ExtractIsoHHMM(lt->Find("endTime")->AsString())
                                       : "";
            if (!st.empty() && !et.empty()) {
                out->lightning_window = st + "-" + et;
            }
            arr = lt->Find("data");
        } else if (lt->IsArray()) {
            arr = lt;
        }
        if (arr && arr->IsArray()) {
            for (const auto& item : arr->arr) {
                const JsonVal* place = item.Find("place");
                const JsonVal* occur = item.Find("occur");
                if (place && place->IsString() && occur && occur->AsBool(false)) {
                    out->lightning_regions.push_back(place->sval);
                    MarkRegionText(place->sval, false, false, true, out);
                }
            }
        }
    }

    CollectStringOrArray(root.Find("warningMessage"), &out->rhrread_warnings);
    CollectStringOrArray(root.Find("tcmessage"), &out->tc_messages);
    CollectStringOrArray(root.Find("rainstormReminder"), &out->rhrread_warnings);

    out->has_rhrread = true;
    return true;
}

bool ParseFlwJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    if (const JsonVal* v = root.Find("generalSituation")) out->flw_general_situation = v->AsString();
    if (const JsonVal* v = root.Find("forecastPeriod")) out->flw_period = v->AsString();
    if (const JsonVal* v = root.Find("forecastDesc")) out->flw_desc = v->AsString();
    if (const JsonVal* v = root.Find("outlook")) out->flw_outlook = v->AsString();
    if (const JsonVal* v = root.Find("tcInfo")) out->flw_tc_info = v->AsString();
    if (const JsonVal* v = root.Find("updateTime")) out->flw_update_time = ExtractIsoHHMM(v->AsString());

    out->has_flw = true;
    return true;
}

bool ParseFndJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    out->forecast = {};
    if (const JsonVal* v = root.Find("generalSituation")) out->fnd_general_situation = v->AsString();
    if (const JsonVal* v = root.Find("updateTime")) out->fnd_update_time = ExtractIsoHHMM(v->AsString());

    const JsonVal* arr = root.Find("weatherForecast");
    if (!arr || !arr->IsArray()) {
        return false;
    }

    const size_t count = std::min<size_t>(arr->arr.size(), kHkForecastDays);
    for (size_t i = 0; i < count; ++i) {
        const JsonVal& item = arr->arr[i];
        HkForecastDay& day = out->forecast[i];
        day.valid = true;

        if (const JsonVal* d = item.Find("forecastDate")) {
            day.date_raw = d->AsString();
            if (day.date_raw.size() == 8) {
                day.date_short = day.date_raw.substr(4, 2) + "/" + day.date_raw.substr(6, 2);
            } else {
                day.date_short = day.date_raw;
            }
        }
        if (const JsonVal* w = item.Find("week")) {
            day.week_full = w->AsString();
            day.week_short = ShortenWeek(day.week_full);
        }
        if (const JsonVal* mx = item.Find("forecastMaxtemp"); mx && mx->Find("value")) {
            day.max_temp = mx->Find("value")->AsInt(0);
        }
        if (const JsonVal* mn = item.Find("forecastMintemp"); mn && mn->Find("value")) {
            day.min_temp = mn->Find("value")->AsInt(0);
        }
        if (const JsonVal* mxr = item.Find("forecastMaxrh"); mxr && mxr->Find("value")) {
            day.max_rh = mxr->Find("value")->AsInt(0);
        }
        if (const JsonVal* mnr = item.Find("forecastMinrh"); mnr && mnr->Find("value")) {
            day.min_rh = mnr->Find("value")->AsInt(0);
        }
        // HKO uses capital "ForecastIcon"; accept lowercase as fallback too.
        if (const JsonVal* ic = item.Find("ForecastIcon")) {
            day.forecast_icon = ic->AsInt(50);
        } else if (const JsonVal* ic2 = item.Find("forecastIcon")) {
            day.forecast_icon = ic2->AsInt(50);
        }
        if (const JsonVal* p = item.Find("PSR")) day.psr = p->AsString();
        if (const JsonVal* wd = item.Find("forecastWind")) day.wind = wd->AsString();
        if (const JsonVal* wx = item.Find("forecastWeather")) day.weather = wx->AsString();
        day.summary = BuildCompactForecastSummary(day.weather, day.forecast_icon);
    }

    out->has_fnd = count > 0;
    return out->has_fnd;
}

bool ParseWarnsumJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    out->warnings.clear();
    for (const auto& kv : root.obj) {
        if (!kv.second.IsObject()) continue;
        const std::string action = kv.second.Find("actionCode")
                                       ? kv.second.Find("actionCode")->AsString()
                                       : "";
        if (action == "CANCEL") continue;

        HkWarningItem item;
        item.key = kv.first;
        item.action_code = action;
        if (const JsonVal* c = kv.second.Find("code")) item.code = c->AsString();
        if (const JsonVal* n = kv.second.Find("name")) item.name = n->AsString();
        if (const JsonVal* t = kv.second.Find("type"); t && !t->AsString().empty()) {
            // e.g. TC: name="暴雨警告信號", type="黃色" -> "黃色暴雨警告信號"
            // e.g. EN: name="Rainstorm Warning Signal", type="Amber" -> "Amber Rainstorm Warning Signal"
            if (item.name.find(t->AsString()) == std::string::npos) {
                const bool en = IsMostlyAscii(item.name);
                item.name = t->AsString() + (en ? " " : "") + item.name;
            }
        }
        if (const JsonVal* u = kv.second.Find("updateTime")) {
            item.update_time = ExtractIsoHHMM(u->AsString());
        } else if (const JsonVal* u2 = kv.second.Find("issueTime")) {
            item.update_time = ExtractIsoHHMM(u2->AsString());
        }
        const HkLanguage detected = IsMostlyAscii(item.name) ? HkLanguage::kEn : HkLanguage::kTc;
        item.short_label = WarningShortLabel(item.key, item.code, item.name, detected);
        out->warnings.push_back(std::move(item));
    }
    return true;
}

bool ParseWarningInfoJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    const JsonVal* details = root.Find("details");
    if (!details || !details->IsArray()) {
        return true;  // Empty {} when no warnings active
    }

    for (const auto& d : details->arr) {
        if (!d.IsObject()) continue;
        const std::string stmtCode =
            d.Find("warningStatementCode") ? d.Find("warningStatementCode")->AsString() : "";
        const std::string subtype = d.Find("subtype") ? d.Find("subtype")->AsString() : "";
        const std::string upd =
            d.Find("updateTime") ? ExtractIsoHHMM(d.Find("updateTime")->AsString()) : "";

        std::vector<std::string> lines;
        CollectStringOrArray(d.Find("contents"), &lines);

        // Attach to existing warning from warnsum, or append a new entry.
        HkWarningItem* target = nullptr;
        for (auto& w : out->warnings) {
            if (w.key == stmtCode || (!subtype.empty() && w.code == subtype)) {
                target = &w;
                break;
            }
        }
        if (!target && !stmtCode.empty()) {
            HkWarningItem added;
            added.key = stmtCode;
            added.code = subtype.empty() ? stmtCode : subtype;
            added.name = lines.empty() ? stmtCode : lines[0];
            const HkLanguage detected = IsMostlyAscii(added.name) ? HkLanguage::kEn : HkLanguage::kTc;
            added.short_label = WarningShortLabel(added.key, added.code, added.name, detected);
            added.update_time = upd;
            out->warnings.push_back(std::move(added));
            target = &out->warnings.back();
        }
        if (target) {
            target->contents = std::move(lines);
            if (target->update_time.empty()) target->update_time = upd;
        }
    }
    return true;
}

bool ParseSwtJson(const std::string& json, HkWeatherData* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    out->special_tips.clear();
    const JsonVal* arr = root.Find("swt");
    if (!arr || !arr->IsArray()) return true;

    for (const auto& entry : arr->arr) {
        if (!entry.IsObject()) continue;
        HkSpecialTip tip;
        if (const JsonVal* desc = entry.Find("desc")) tip.desc = desc->AsString();
        if (const JsonVal* upd = entry.Find("updateTime")) {
            tip.update_time = ExtractIsoHHMM(upd->AsString());
        }
        if (tip.desc.empty()) continue;

        const std::string low = ToLowerAscii(tip.desc);
        tip.is_heavy_rain_related =
            tip.desc.find("局部地區大雨") != std::string::npos ||
            tip.desc.find("大雨") != std::string::npos ||
            tip.desc.find("暴雨") != std::string::npos ||
            tip.desc.find("雷暴") != std::string::npos ||
            tip.desc.find("水浸") != std::string::npos ||
            tip.desc.find("狂風") != std::string::npos ||
            ContainsICase(low, "localized heavy rain") ||
            ContainsICase(low, "heavy rain") ||
            ContainsICase(low, "rainstorm") ||
            ContainsICase(low, "thunderstorm") ||
            ContainsICase(low, "flooding") ||
            ContainsICase(low, "squally");
        out->special_tips.push_back(std::move(tip));
    }
    return true;
}

void FinalizeWeatherData(HkWeatherData* data) {
    if (!data) return;

    data->rainstorm_level = 0;
    data->typhoon_signal = 0;
    data->typhoon_code.clear();
    data->thunderstorm_active = false;
    data->nt_flood_active = false;
    data->landslip_active = false;
    data->local_heavy_rain_active = false;
    data->any_lightning = !data->lightning_regions.empty();
    data->severe_warning_active = false;
    data->warning_signature.clear();
    data->peak_rain_district = -1;
    data->peak_rain_mm = 0;

    // Sort active warnings by HKO severity priority so the most critical
    // emblems (Typhoon -> Rainstorm -> Tsunami -> Flood -> Landslip -> Thunderstorm)
    // always lead on Page 1.
    std::stable_sort(data->warnings.begin(), data->warnings.end(),
                     [](const HkWarningItem& a, const HkWarningItem& b) {
                         return WarningSeverityRank(a) > WarningSeverityRank(b);
                     });

    for (int i = 0; i < kHkDistrictCount; ++i) {
        data->districts[i].heavy_rain_advisory = false;
        data->districts[i].thunder_affected = false;
        data->districts[i].flood_affected = false;
        if (data->districts[i].lightning_occur) {
            data->any_lightning = true;
        }
        if (data->districts[i].rain_valid && data->districts[i].rain_max_mm > data->peak_rain_mm) {
            data->peak_rain_mm = data->districts[i].rain_max_mm;
            data->peak_rain_district = i;
        }
        // >= 70 mm/hr meets HKO Localized Heavy Rain benchmark even if swt is delayed.
        if (data->districts[i].rain_valid && data->districts[i].rain_max_mm >= 70) {
            data->districts[i].heavy_rain_advisory = true;
            data->local_heavy_rain_active = true;
        }
    }

    for (const auto& w : data->warnings) {
        if (w.key == "WTCSGNL" || w.code.rfind("TC", 0) == 0) {
            data->typhoon_code = w.code;
            if (w.code == "TC10") data->typhoon_signal = 10;
            else if (w.code == "TC9") data->typhoon_signal = 9;
            else if (w.code.rfind("TC8", 0) == 0) data->typhoon_signal = 8;
            else if (w.code == "TC3") data->typhoon_signal = 3;
            else if (w.code == "TC1") data->typhoon_signal = 1;
        }
        if (w.key == "WRAIN" || w.code == "WRAINA" || w.code == "WRAINR" || w.code == "WRAINB") {
            const std::string wlow = ToLowerAscii(w.name);
            if (w.code == "WRAINB" || w.name.find("黑") != std::string::npos ||
                ContainsICase(wlow, "black")) {
                data->rainstorm_level = std::max<uint8_t>(data->rainstorm_level, 3);
            } else if (w.code == "WRAINR" || w.name.find("紅") != std::string::npos ||
                       ContainsICase(wlow, "red")) {
                data->rainstorm_level = std::max<uint8_t>(data->rainstorm_level, 2);
            } else {
                data->rainstorm_level = std::max<uint8_t>(data->rainstorm_level, 1);
            }
        }
        if (w.key == "WTS" || w.code == "WTS") {
            data->thunderstorm_active = true;
            std::string joined;
            for (const auto& line : w.contents) joined += line + " ";
            MarkRegionText(joined, true, false, false, data);
        }
        if (w.key == "WFNTSA" || w.code == "WFNTSA") {
            data->nt_flood_active = true;
            data->districts[static_cast<int>(HkDistrictId::kNorth)].flood_affected = true;
            data->districts[static_cast<int>(HkDistrictId::kYuenLong)].flood_affected = true;
        }
        if (w.key == "WL" || w.code == "WL") {
            data->landslip_active = true;
        }
    }

    // Check special weather tips (including Localized Heavy Rain Advisory, TC & EN)
    for (const auto& tip : data->special_tips) {
        const std::string low = ToLowerAscii(tip.desc);
        if (tip.desc.find("局部地區大雨") != std::string::npos ||
            tip.desc.find("錄得超過") != std::string::npos ||
            ContainsICase(low, "localized heavy rain") ||
            ContainsICase(low, "exceeded") ||
            ContainsICase(low, "exceeding")) {
            data->local_heavy_rain_active = true;
            MarkRegionText(tip.desc, false, true, false, data);
        }
        if (tip.desc.find("雷暴") != std::string::npos ||
            ContainsICase(low, "thunderstorm")) {
            MarkRegionText(tip.desc, true, false, false, data);
        }
    }

    // Fallback check on rhrread warningMessage if warnsum was empty/unreachable (TC & EN)
    for (const auto& msg : data->rhrread_warnings) {
        const std::string low = ToLowerAscii(msg);
        if ((msg.find("十號颶風") != std::string::npos || ContainsICase(low, "no. 10")) &&
            data->typhoon_signal < 10) {
            data->typhoon_signal = 10; data->typhoon_code = "TC10";
        } else if ((msg.find("九號烈風") != std::string::npos || ContainsICase(low, "no. 9")) &&
                   data->typhoon_signal < 9) {
            data->typhoon_signal = 9; data->typhoon_code = "TC9";
        } else if ((msg.find("八號東北") != std::string::npos || ContainsICase(low, "no. 8 northeast")) &&
                   data->typhoon_signal < 8) {
            data->typhoon_signal = 8; data->typhoon_code = "TC8NE";
        } else if ((msg.find("八號東南") != std::string::npos || ContainsICase(low, "no. 8 southeast")) &&
                   data->typhoon_signal < 8) {
            data->typhoon_signal = 8; data->typhoon_code = "TC8SE";
        } else if ((msg.find("八號西北") != std::string::npos || ContainsICase(low, "no. 8 northwest")) &&
                   data->typhoon_signal < 8) {
            data->typhoon_signal = 8; data->typhoon_code = "TC8NW";
        } else if ((msg.find("八號西南") != std::string::npos || ContainsICase(low, "no. 8 southwest")) &&
                   data->typhoon_signal < 8) {
            data->typhoon_signal = 8; data->typhoon_code = "TC8SW";
        } else if ((msg.find("三號強風") != std::string::npos || ContainsICase(low, "no. 3")) &&
                   data->typhoon_signal < 3) {
            data->typhoon_signal = 3; data->typhoon_code = "TC3";
        } else if ((msg.find("一號戒備") != std::string::npos || ContainsICase(low, "no. 1")) &&
                   data->typhoon_signal < 1) {
            data->typhoon_signal = 1; data->typhoon_code = "TC1";
        }
        if (msg.find("雷暴警告") != std::string::npos || ContainsICase(low, "thunderstorm warning")) {
            data->thunderstorm_active = true;
        }
        if (msg.find("黑色暴雨") != std::string::npos || ContainsICase(low, "black rainstorm")) {
            data->rainstorm_level = 3;
        } else if (msg.find("紅色暴雨") != std::string::npos || ContainsICase(low, "red rainstorm")) {
            data->rainstorm_level = std::max<uint8_t>(data->rainstorm_level, 2);
        } else if (msg.find("黃色暴雨") != std::string::npos || ContainsICase(low, "amber rainstorm")) {
            data->rainstorm_level = std::max<uint8_t>(data->rainstorm_level, 1);
        }
        if (msg.find("新界北部水浸") != std::string::npos ||
            ContainsICase(low, "flooding in the northern new territories")) {
            data->nt_flood_active = true;
            data->districts[static_cast<int>(HkDistrictId::kNorth)].flood_affected = true;
            data->districts[static_cast<int>(HkDistrictId::kYuenLong)].flood_affected = true;
        }
        if (msg.find("山泥傾瀉") != std::string::npos || ContainsICase(low, "landslip warning")) {
            data->landslip_active = true;
        }
    }

    data->severe_warning_active =
        (data->typhoon_signal > 0) ||
        (data->rainstorm_level > 0) ||
        data->thunderstorm_active ||
        data->nt_flood_active ||
        data->landslip_active ||
        data->local_heavy_rain_active;

    // Build deterministic fingerprint for new/escalated warning detection
    std::string sig;
    for (const auto& w : data->warnings) {
        if (!sig.empty()) sig += ",";
        sig += (w.code.empty() ? w.key : w.code);
    }
    if (data->local_heavy_rain_active) {
        if (!sig.empty()) sig += ",";
        sig += "LHR";
    }
    data->warning_signature = std::move(sig);

    // Ensure Page 5 (日出日落) always has valid today & tomorrow sun times.
    int base_y = data->rhrread_year;
    int base_m = data->rhrread_month;
    int base_d = data->rhrread_day;
    if (base_y < 2000 && data->forecast[0].valid && data->forecast[0].date_raw.size() >= 8) {
        // forecast[0] is typically tomorrow or today; use it if rhrread date is absent.
        base_y = std::atoi(data->forecast[0].date_raw.substr(0, 4).c_str());
        base_m = std::atoi(data->forecast[0].date_raw.substr(4, 2).c_str());
        base_d = std::atoi(data->forecast[0].date_raw.substr(6, 2).c_str());
    }
    if (base_y >= 2000 && base_m >= 1 && base_m <= 12 && base_d >= 1 && base_d <= 31) {
        if (!data->sun_today.valid) {
            ComputeHkSunDay(base_y, base_m, base_d, &data->sun_today);
        }
        int ty = 0, tm = 0, td = 0;
        OffsetCalendarDate(data->sun_today.year, data->sun_today.month,
                           data->sun_today.day, 1, &ty, &tm, &td);
        if (!data->sun_tomorrow.valid ||
            data->sun_tomorrow.year != ty ||
            data->sun_tomorrow.month != tm ||
            data->sun_tomorrow.day != td) {
            ComputeHkSunDay(ty, tm, td, &data->sun_tomorrow);
        }
        if (data->sun_today.valid && data->sun_tomorrow.valid) {
            data->sun_tomorrow.daylight_delta_min =
                data->sun_tomorrow.daylight_min - data->sun_today.daylight_min;
        }
    }
}

namespace {

bool IsLeapYear(int y) {
    return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}

int DaysInMonth(int y, int m) {
    static constexpr int kDays[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 30;
    if (m == 2 && IsLeapYear(y)) return 29;
    return kDays[m];
}

int DayOfYear(int y, int m, int d) {
    int n = d;
    for (int i = 1; i < m; ++i) n += DaysInMonth(y, i);
    return n;
}

std::string FormatMinutesHHMM(int mins) {
    int m = mins % 1440;
    if (m < 0) m += 1440;
    const unsigned um = static_cast<unsigned>(m);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02u:%02u", (um / 60U) % 24U, um % 60U);
    return buf;
}

void ComputeHkSunCore(int year, int month, int day, HkSunDay* out) {
    // Hong Kong Observatory Headquarters: 22.3019° N, 114.1742° E, UTC+8
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDegToRad = kPi / 180.0;
    constexpr double kRadToDeg = 180.0 / kPi;
    constexpr double kLatDeg = 22.3019;
    constexpr double kLonDeg = 114.1742;
    constexpr double kTzHours = 8.0;

    const double days_in_yr = IsLeapYear(year) ? 366.0 : 365.0;
    const int n = DayOfYear(year, month, day);
    const double gamma = (2.0 * kPi / days_in_yr) * (static_cast<double>(n) - 1.0);

    const double eqtime = 229.18 * (0.000075 +
                                    0.001868 * std::cos(gamma) -
                                    0.032077 * std::sin(gamma) -
                                    0.014615 * std::cos(2.0 * gamma) -
                                    0.040849 * std::sin(2.0 * gamma));

    const double decl = 0.006918 -
                        0.399912 * std::cos(gamma) +
                        0.070257 * std::sin(gamma) -
                        0.006758 * std::cos(2.0 * gamma) +
                        0.000907 * std::sin(2.0 * gamma) -
                        0.002697 * std::cos(3.0 * gamma) +
                        0.001480 * std::sin(3.0 * gamma);

    const double lat_r = kLatDeg * kDegToRad;
    auto calc_ha_deg = [&](double zenith_deg) -> double {
        double cos_ha = (std::cos(zenith_deg * kDegToRad) /
                         (std::cos(lat_r) * std::cos(decl))) -
                        std::tan(lat_r) * std::tan(decl);
        cos_ha = std::clamp(cos_ha, -1.0, 1.0);
        return std::acos(cos_ha) * kRadToDeg;
    };

    const double snoon = 720.0 - 4.0 * kLonDeg - eqtime + kTzHours * 60.0;
    const double ha_sun = calc_ha_deg(90.833);
    const double ha_civ = calc_ha_deg(96.0);

    const double sin_alt = std::clamp(
        std::sin(lat_r) * std::sin(decl) + std::cos(lat_r) * std::cos(decl),
        -1.0, 1.0);

    out->valid = true;
    out->from_hko_api = false;
    out->year = year;
    out->month = month;
    out->day = day;

    char iso[32];
    std::snprintf(iso, sizeof(iso), "%04d-%02d-%02d", year, month, day);
    out->date_iso = iso;
    char sh[24];
    std::snprintf(sh, sizeof(sh), "%02d/%02d", month, day);
    out->date_short = sh;

    out->dawn_min = static_cast<int>(std::lround(snoon - 4.0 * ha_civ));
    out->sunrise_min = static_cast<int>(std::lround(snoon - 4.0 * ha_sun));
    out->transit_min = static_cast<int>(std::lround(snoon));
    out->sunset_min = static_cast<int>(std::lround(snoon + 4.0 * ha_sun));
    out->dusk_min = static_cast<int>(std::lround(snoon + 4.0 * ha_civ));
    out->daylight_min = std::max(0, out->sunset_min - out->sunrise_min);

    out->dawn_hhmm = FormatMinutesHHMM(out->dawn_min);
    out->sunrise_hhmm = FormatMinutesHHMM(out->sunrise_min);
    out->transit_hhmm = FormatMinutesHHMM(out->transit_min);
    out->sunset_hhmm = FormatMinutesHHMM(out->sunset_min);
    out->dusk_hhmm = FormatMinutesHHMM(out->dusk_min);

    out->max_altitude_deg = static_cast<float>(std::asin(sin_alt) * kRadToDeg);
    out->solar_decl_rad = static_cast<float>(decl);
}

bool ParseIsoDateYMD(const std::string& s, int* y, int* m, int* d) {
    if (s.size() >= 10 && s[4] == '-' && s[7] == '-') {
        const int yy = std::atoi(s.substr(0, 4).c_str());
        const int mm = std::atoi(s.substr(5, 2).c_str());
        const int dd = std::atoi(s.substr(8, 2).c_str());
        if (yy >= 1900 && mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31) {
            *y = yy;
            *m = mm;
            *d = dd;
            return true;
        }
    }
    return false;
}

}  // namespace

void OffsetCalendarDate(int year, int month, int day, int delta_days,
                        int* out_y, int* out_m, int* out_d) {
    int y = year;
    int m = month;
    int d = day + delta_days;
    while (d > DaysInMonth(y, m)) {
        d -= DaysInMonth(y, m);
        if (++m > 12) {
            m = 1;
            ++y;
        }
    }
    while (d < 1) {
        if (--m < 1) {
            m = 12;
            --y;
        }
        d += DaysInMonth(y, m);
    }
    if (out_y) *out_y = y;
    if (out_m) *out_m = m;
    if (out_d) *out_d = d;
}

int ParseHHMMMinutes(const std::string& hhmm) {
    if (hhmm.size() < 4) return -1;
    const size_t colon = hhmm.find(':');
    if (colon == std::string::npos || colon == 0 || colon + 2 > hhmm.size()) {
        return -1;
    }
    const int hh = std::atoi(hhmm.substr(0, colon).c_str());
    const int mm = std::atoi(hhmm.substr(colon + 1, 2).c_str());
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return -1;
    return hh * 60 + mm;
}

void ComputeHkSunDay(int year, int month, int day, HkSunDay* out) {
    if (!out || year < 1900 || month < 1 || month > 12 || day < 1 || day > 31) return;
    ComputeHkSunCore(year, month, day, out);

    int py = 0, pm = 0, pd = 0;
    OffsetCalendarDate(year, month, day, -1, &py, &pm, &pd);
    HkSunDay prev;
    ComputeHkSunCore(py, pm, pd, &prev);
    out->daylight_delta_min = out->daylight_min - prev.daylight_min;
}

bool ParseSrsJson(const std::string& json, HkSunDay* out) {
    if (!out) return false;
    JsonVal root;
    if (!JsonParser(json).Parse(&root) || !root.IsObject()) {
        return false;
    }

    int date_col = 0;
    int rise_col = 1;
    int tran_col = 2;
    int set_col = 3;

    if (const JsonVal* fields = root.Find("fields"); fields && fields->IsArray()) {
        for (size_t i = 0; i < fields->arr.size(); ++i) {
            const std::string f = ToLowerAscii(fields->arr[i].AsString());
            if (f.find("date") != std::string::npos || f.find("yyyy") != std::string::npos ||
                f.find("日期") != std::string::npos) {
                date_col = static_cast<int>(i);
            } else if (f.find("rise") != std::string::npos || f.find("日出") != std::string::npos) {
                rise_col = static_cast<int>(i);
            } else if (f.find("tran") != std::string::npos || f.find("中天") != std::string::npos) {
                tran_col = static_cast<int>(i);
            } else if (f.find("set") != std::string::npos || f.find("日落") != std::string::npos) {
                set_col = static_cast<int>(i);
            }
        }
    }

    const JsonVal* data_arr = root.Find("data");
    if (!data_arr || !data_arr->IsArray() || data_arr->arr.empty()) {
        return false;
    }

    for (const auto& row : data_arr->arr) {
        if (!row.IsArray()) continue;
        const int max_col = std::max({date_col, rise_col, tran_col, set_col});
        if (static_cast<int>(row.arr.size()) <= max_col) continue;

        const std::string date_s = row.arr[date_col].AsString();
        const std::string rise_s = row.arr[rise_col].AsString();
        const std::string tran_s = row.arr[tran_col].AsString();
        const std::string set_s = row.arr[set_col].AsString();

        const int rise_m = ParseHHMMMinutes(rise_s);
        const int set_m = ParseHHMMMinutes(set_s);
        if (rise_m < 0 || set_m < 0 || set_m <= rise_m) continue;

        int y = 0, m = 0, d = 0;
        if (ParseIsoDateYMD(date_s, &y, &m, &d)) {
            // Seed civil dawn/dusk, solar declination, max altitude, and delta via NOAA
            ComputeHkSunDay(y, m, d, out);
        } else {
            out->valid = true;
            out->date_iso = date_s;
        }

        const int tran_m = ParseHHMMMinutes(tran_s);
        out->from_hko_api = true;
        out->sunrise_min = rise_m;
        out->sunrise_hhmm = FormatMinutesHHMM(rise_m);
        out->sunset_min = set_m;
        out->sunset_hhmm = FormatMinutesHHMM(set_m);
        if (tran_m >= 0) {
            out->transit_min = tran_m;
            out->transit_hhmm = FormatMinutesHHMM(tran_m);
        } else {
            out->transit_min = (rise_m + set_m) / 2;
            out->transit_hhmm = FormatMinutesHHMM(out->transit_min);
        }
        out->daylight_min = std::max(0, out->sunset_min - out->sunrise_min);
        return true;
    }

    return false;
}

}  // namespace hk_weather
