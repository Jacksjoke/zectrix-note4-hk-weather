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
// Parses HKO Open Data SRS (Sunrise, Sun Transit, Sunset) JSON into one HkSunDay.
bool ParseSrsJson(const std::string& json, HkSunDay* out);

// Offline NOAA astronomical calculator for Hong Kong Observatory (22.3019 N, 114.1742 E, HKT).
void ComputeHkSunDay(int year, int month, int day, HkSunDay* out);
// Calendar arithmetic helper (handles leap years and month/year rollovers).
void OffsetCalendarDate(int year, int month, int day, int delta_days,
                        int* out_y, int* out_m, int* out_d);
// Parses "HH:MM" into minutes since 00:00 (returns -1 on invalid input).
int ParseHHMMMinutes(const std::string& hhmm);

// Cross-correlates warnings, swt, rainfall and lightning into district-level
// severe-weather flags for Page 4 and fills Page 5 sun times if not yet populated.
void FinalizeWeatherData(HkWeatherData* data);

// Compact localized label for any HKO warning signal key/code.
std::string WarningShortLabel(const std::string& key, const std::string& code,
                              const std::string& name, HkLanguage lang = HkLanguage::kTc);

// Helpers for ISO-8601 timestamps like "2026-12-03T20:02:00+08:00".
std::string ExtractIsoHHMM(const std::string& iso);
std::string ExtractIsoMMDD(const std::string& iso);

}  // namespace hk_weather

#endif  // HK_WEATHER_PARSER_H_
