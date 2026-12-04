#ifndef HK_WEATHER_PARSER_H_
#define HK_WEATHER_PARSER_H_

#include <string>

#include "hk_weather_model.h"

namespace hk_weather {

bool ParseRhrreadJson(const std::string& json, HkWeatherData* out);
bool ParseFlwJson(const std::string& json, HkWeatherData* out);
bool ParseFndJson(const std::string& json, HkWeatherData* out);
bool ParseWarnsumJson(const std::string& json, HkWeatherData* out);
bool ParseWarningInfoJson(const std::string& json, HkWeatherData* out);
bool ParseSwtJson(const std::string& json, HkWeatherData* out);

// Cross-correlates warnings, swt, rainfall and lightning into district-level
// severe-weather flags for Page 4 (大雨及雷暴區域資訊).
void FinalizeWeatherData(HkWeatherData* data);

// Compact localized label for any HKO warning signal key/code.
std::string WarningShortLabel(const std::string& key, const std::string& code,
                              const std::string& name, HkLanguage lang = HkLanguage::kTc);

// Helpers for ISO-8601 timestamps like "2026-12-03T20:02:00+08:00".
std::string ExtractIsoHHMM(const std::string& iso);
std::string ExtractIsoMMDD(const std::string& iso);

}  // namespace hk_weather

#endif  // HK_WEATHER_PARSER_H_
