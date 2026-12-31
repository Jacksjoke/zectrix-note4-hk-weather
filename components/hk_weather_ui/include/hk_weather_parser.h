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
// Parses HKO Open Data MRS (Moonrise, Moon Transit, Moonset) JSON into HkMoonDay.
bool ParseMrsJson(const std::string& json, HkMoonDay* out);
// Parses HKO Open Data HLT (Astronomical High/Low Tides) JSON for a day & station.
bool ParseHltJson(const std::string& json, const std::string& station_code,
                  int year, HkAstroTideData* out);
// Parses HKO Open Data HHOT (Hourly Heights of Astronomical Tides) JSON for a day & station.
bool ParseHhotJson(const std::string& json, const std::string& station_code,
                   int year, HkAstroTideData* out);
// Parses HKO Real-Time Tide CSV (ALL_en.csv, 5-min provisional sea levels across 7 stations).
bool ParseLiveTideCsv(const std::string& csv, HkAstroTideData* out);

// HKO Tropical Cyclone list entry from https://www.weather.gov.hk/wxinfo/currwx/tc_list.xml
struct HkTcListEntry {
    std::string id;
    std::string tc_name;
    std::string en_name;
    std::string track_url;
};

// Parses HKO tc_list.xml (returns true whenever XML is valid; out_entries is empty when no TC active).
bool ParseTcListXml(const std::string& xml, std::vector<HkTcListEntry>* out_entries);
// Parses HKO hko_tctrack_{id}.xml into one HkWeatherData::TcStorm (converts UTC timestamps to HKT).
bool ParseTcTrackXml(const std::string& xml, const std::string& id,
                     const std::string& tc_name, const std::string& en_name,
                     HkWeatherData::TcStorm* out);
// Localized label and short code for HKO TC intensity category (0..8).
const char* TcIntensityLabel(uint8_t intensity, HkLanguage lang = HkLanguage::kTc);
const char* TcIntensityShortCode(uint8_t intensity);

// Offline NOAA astronomical calculator for Hong Kong Observatory (22.3019 N, 114.1742 E, HKT).
void ComputeHkSunDay(int year, int month, int day, HkSunDay* out);
// High-precision Meeus lunar phase, illumination %, age, and Spring/Neap tide regime (HKT).
void ComputeHkMoonPhase(int year, int month, int day, int minute_of_day_hkt, HkMoonDay* out);
// Localized lunar phase name (0..7) and Spring/Neap tide regime name (0..2).
const char* MoonPhaseLabel(uint8_t phase_index, HkLanguage lang = HkLanguage::kTc);
const char* TideRegimeLabel(uint8_t regime, HkLanguage lang = HkLanguage::kTc);
// Interpolate astronomical tide height (mCD) & trend (+1 rising / -1 falling) at minute_of_day.
bool EvaluateAstroTideAtMinute(const HkAstroTideData& td, int minute_of_day,
                               float* out_height_m, int* out_trend = nullptr);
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
// Parses RFC 7231 HTTP Date headers (e.g. "Tue, 29 Dec 2026 16:16:43 GMT") into UTC epoch seconds.
bool ParseHttpDateUtc(const std::string& http_date, int64_t* out_epoch_utc);
// Parses ISO-8601 timestamp with timezone offset (e.g. "2026-12-30T00:02:00+08:00") into UTC epoch.
bool ParseIso8601EpochUtc(const std::string& iso, int64_t* out_epoch_utc);

}  // namespace hk_weather

#endif  // HK_WEATHER_PARSER_H_
