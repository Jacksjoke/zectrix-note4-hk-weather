#ifndef HK_WEATHER_MODEL_H_
#define HK_WEATHER_MODEL_H_

#include <array>
#include <cstdint>
#include <string>
#include <vector>

constexpr int kHkDistrictCount = 18;
constexpr int kHkForecastDays = 9;
constexpr int kHkTideStationCount = 7;

enum class HkLanguage : uint8_t {
    kTc = 0,  // 繁體中文 (HKO lang=tc)
    kEn = 1,  // English  (HKO lang=en)
};

enum class HkPage : uint8_t {
    kLocalWeather = 0,     // ① 本區天氣
    kNineDayForecast = 1,  // ② 九天預報
    kDistrictMap = 2,      // ③ 十八區實時地圖
    kHeavyRainThunder = 3, // ④ 大雨及雷暴區域資訊
    kStormTrack = 4,       // ⑤ 風暴路徑圖
    kAstroTide = 5,        // ⑥ 天文及潮位
    kCount = 6,
};

inline HkPage NextHkPage(HkPage page) {
    return static_cast<HkPage>((static_cast<uint8_t>(page) + 1) %
                               static_cast<uint8_t>(HkPage::kCount));
}

inline HkPage PrevHkPage(HkPage page) {
    return static_cast<HkPage>((static_cast<uint8_t>(page) +
                                static_cast<uint8_t>(HkPage::kCount) - 1) %
                               static_cast<uint8_t>(HkPage::kCount));
}

enum class HkRegionGroup : uint8_t {
    kHongKongIsland = 0,  // 港島
    kKowloon = 1,         // 九龍
    kNewTerritories = 2,  // 新界
    kIslands = 3,         // 離島
};

enum class HkDistrictId : uint8_t {
    kCentralWestern = 0,  // 中西區
    kWanChai = 1,         // 灣仔
    kEastern = 2,         // 東區
    kSouthern = 3,        // 南區
    kYauTsimMong = 4,     // 油尖旺
    kShamShuiPo = 5,      // 深水埗
    kKowloonCity = 6,     // 九龍城
    kWongTaiSin = 7,      // 黃大仙
    kKwunTong = 8,        // 觀塘
    kKwaiTsing = 9,       // 葵青
    kTsuenWan = 10,       // 荃灣
    kTuenMun = 11,        // 屯門
    kYuenLong = 12,       // 元朗
    kNorth = 13,          // 北區
    kTaiPo = 14,          // 大埔
    kShaTin = 15,         // 沙田
    kSaiKung = 16,        // 西貢
    kIslands = 17,        // 離島區
};

struct HkDistrictWeather {
    bool temp_valid = false;
    int temp_c = 0;
    std::string temp_station;

    bool rain_valid = false;
    bool rain_has_min = false;
    int rain_min_mm = 0;
    int rain_max_mm = 0;
    bool rain_maintenance = false;

    bool lightning_occur = false;
    bool heavy_rain_advisory = false;
    bool thunder_affected = false;
    bool flood_affected = false;
};

struct HkForecastDay {
    bool valid = false;
    std::string date_raw;     // "20261204"
    std::string date_short;   // "12/04"
    std::string week_full;    // "星期五"
    std::string week_short;   // "週五"
    int min_temp = 0;
    int max_temp = 0;
    int min_rh = 0;
    int max_rh = 0;
    int forecast_icon = 50;
    std::string psr;          // "低" / "中低" / "中" / "中高" / "高"
    std::string wind;
    std::string weather;
    std::string summary;      // Compact 1-line TC summary for 3x3 card
};

struct HkWarningItem {
    std::string key;          // e.g. "WRAIN", "WTS", "WFNTSA", "WTCSGNL"
    std::string code;         // e.g. "WRAINA", "WRAINR", "WRAINB", "WTS"
    std::string name;         // e.g. "黃色暴雨警告信號" / "雷暴警告"
    std::string short_label;  // e.g. "黃雨", "雷暴", "水浸", "三號風球"
    std::string action_code;  // "ISSUE", "REISSUE", "EXTEND", "CANCEL"
    std::string update_time;  // "HH:MM"
    std::vector<std::string> contents;
};

struct HkSpecialTip {
    std::string desc;
    std::string update_time;
    bool is_heavy_rain_related = false;
};

struct HkSunDay {
    bool valid = false;
    bool from_hko_api = false;  // true = HKO Open Data SRS, false = NOAA HK calc
    int year = 0;
    int month = 0;
    int day = 0;
    std::string date_iso;       // "2026-12-05"
    std::string date_short;     // "12/05"

    int dawn_min = 0;           // Civil dawn (-6°), minutes from 00:00 HKT
    int sunrise_min = 0;        // Official sunrise (-0.833°), minutes from 00:00 HKT
    int transit_min = 0;        // Solar noon (meridian transit), minutes from 00:00 HKT
    int sunset_min = 0;         // Official sunset (-0.833°), minutes from 00:00 HKT
    int dusk_min = 0;           // Civil dusk (-6°), minutes from 00:00 HKT
    int daylight_min = 0;       // sunset_min - sunrise_min
    int daylight_delta_min = 0; // vs previous day (e.g. -1, 0, +1)

    std::string dawn_hhmm;      // "06:25"
    std::string sunrise_hhmm;   // "06:49"
    std::string transit_hhmm;   // "12:14"
    std::string sunset_hhmm;    // "17:39"
    std::string dusk_hhmm;      // "18:04"

    float max_altitude_deg = 0.0f;  // Peak solar elevation at transit (degrees)
    float solar_decl_rad = 0.0f;    // Solar declination (radians) for 24h curve
};

struct HkTideExtreme {
    bool valid = false;
    bool is_high = false;     // true = High Tide (高潮), false = Low Tide (低潮)
    int time_min = 0;         // Minutes since 00:00 HKT [0..1439]
    std::string time_hhmm;    // "01:43"
    float height_m = 0.0f;    // Metres above Chart Datum (mCD)
};

struct HkLiveTideReading {
    bool valid = false;
    bool maintenance = false;  // true if HKO reports "-------"
    std::string date_iso;      // "2026-12-31"
    std::string time_hhmm;     // "01:40"
    float height_m = 0.0f;     // Real-time measured sea level (mCD)
};

struct HkMoonDay {
    bool valid = false;
    bool from_hko_api = false;  // true = HKO Open Data MRS
    int year = 0;
    int month = 0;
    int day = 0;
    std::string date_iso;       // "2026-12-31"

    std::string moonrise_hhmm;  // "00:12" or "" (no moonrise today)
    std::string transit_hhmm;   // "05:35" or ""
    std::string moonset_hhmm;   // "11:40" or ""

    float phase_01 = 0.0f;         // 0.0=New, 0.25=First Qtr, 0.5=Full, 0.75=Last Qtr
    int illumination_pct = 0;      // 0..100%
    float lunar_age_days = 0.0f;   // 0.0..29.53 days
    uint8_t phase_index = 0;       // 0..7 (8 classic lunar phases)
    uint8_t tide_regime = 1;       // 0=Neap(小潮), 1=Moderate(中潮), 2=Spring(大潮)
};

struct HkAstroTideData {
    int station_index = 0;           // Index in kHkTideStations (0 = QUB 鰂魚涌)
    std::string station_code = "QUB";
    int tide_year = 0;
    int tide_month = 0;
    int tide_day = 0;

    bool has_hlt = false;
    int extreme_count = 0;
    std::array<HkTideExtreme, 4> extremes = {};

    bool has_hhot = false;
    std::array<float, 24> hourly_m = {};  // 01:00..24:00 HKT astronomical heights (mCD)

    bool has_live_tides = false;
    std::string live_update_time;         // "01:40"
    std::array<HkLiveTideReading, kHkTideStationCount> live_stations = {};

    HkMoonDay moon_today;
};

struct HkWeatherData {
    bool has_rhrread = false;
    bool has_flw = false;
    bool has_fnd = false;

    // Current report (rhrread)
    std::string rhrread_update_time;   // "HH:MM"
    std::string rhrread_update_date;   // "MM/DD"
    int rhrread_year = 0;
    int rhrread_month = 0;
    int rhrread_day = 0;
    std::string rainfall_window;       // "18:45-19:45"
    std::string lightning_window;      // "19:00-20:00"
    int primary_icon = 50;
    int secondary_icon = 0;
    bool humidity_valid = false;
    int humidity_percent = 0;
    bool uv_valid = false;
    float uv_value = 0.0f;
    std::string uv_desc;
    std::array<HkDistrictWeather, kHkDistrictCount> districts = {};
    std::vector<std::string> lightning_regions;
    std::vector<std::string> rhrread_warnings;
    std::vector<std::string> tc_messages;

    // Local weather forecast (flw)
    std::string flw_period;
    std::string flw_general_situation;
    std::string flw_desc;
    std::string flw_outlook;
    std::string flw_tc_info;
    std::string flw_update_time;

    // 9-day forecast (fnd)
    std::string fnd_general_situation;
    std::string fnd_update_time;
    std::array<HkForecastDay, kHkForecastDays> forecast = {};

    // Warnings & special tips (warnsum + warningInfo + swt)
    std::vector<HkWarningItem> warnings;
    std::vector<HkSpecialTip> special_tips;

    // Derived severe-weather flags for Page 1 & Page 4 & adaptive polling
    uint8_t rainstorm_level = 0;       // 0=無, 1=黃雨, 2=紅雨, 3=黑雨
    uint8_t typhoon_signal = 0;        // 0=無, 1, 3, 8, 9, 10
    std::string typhoon_code;          // "TC1", "TC3", "TC8NE", "TC8SE", "TC8NW", "TC8SW", "TC9", "TC10"
    bool thunderstorm_active = false;
    bool nt_flood_active = false;
    bool landslip_active = false;
    bool local_heavy_rain_active = false;
    bool any_lightning = false;
    bool severe_warning_active = false;
    std::string warning_signature;     // Canonical active warning fingerprint for change detection
    int peak_rain_district = -1;
    int peak_rain_mm = 0;

    // Daily Sunrise, Transit & Sunset (HKO Open Data SRS + NOAA HK fallback, shown on Page 6)
    HkSunDay sun_today;
    HkSunDay sun_tomorrow;

    // Tropical Cyclone Track (Page 5: HKO tc_list.xml + hko_tctrack_{id}.xml)
    struct TcPoint {
        float lat = 0.0f;           // Degrees North (positive N)
        float lon = 0.0f;           // Degrees East (positive E)
        bool is_key_fix = false;    // True when <Time> is provided (not an interpolated curve point)
        uint8_t intensity = 0;      // 0=Unknown, 1=LPA, 2=TD, 3=TS, 4=STS, 5=TY, 6=ST, 7=SuperT, 8=EL
        int wind_kmh = 0;           // Max sustained wind near center (km/h)
        std::string time_hkt_short; // "10/30 14:00" (HKT)
        std::string day_label;      // "30日" / "30"
    };

    struct TcStorm {
        bool valid = false;
        std::string id;             // 4-digit HKO TCID e.g. "1829"
        std::string tc_name;        // Traditional Chinese name e.g. "玉兔"
        std::string en_name;        // English name e.g. "YUTU"
        std::string bulletin_time;  // "10/30 01:00" HKT

        TcPoint current;
        std::vector<TcPoint> past;
        std::vector<TcPoint> forecast;

        int dist_hk_km = 0;         // Current Haversine distance from Hong Kong (km)
        float bearing_from_hk_deg = 0.0f;  // Azimuth from HK to storm center (0=N, 90=E, 180=S, 270=W)
        int cpa_km = 0;             // Closest forecast approach distance to Hong Kong (km)
        std::string cpa_time_hkt;   // HKT time of closest forecast approach
    };

    struct TcTrackData {
        bool checked = false;       // True once tc_list.xml has been fetched at least once
        std::string check_time;     // HKT "HH:MM" of latest tc_list.xml check
        std::vector<TcStorm> storms;  // Sorted by proximity to Hong Kong (closest first)
    };

    TcTrackData tc_track;

    // Astronomy & Tides (Page 6: HKO HLT, HHOT, MRS, real-time ALL_en.csv + Meeus Moon)
    HkAstroTideData astro_tide;

    std::string last_error;
};

struct HkDeviceStatus {
    bool wifi_connected = false;
    int wifi_rssi = 0;
    std::string wifi_ssid;
    std::string ip_address;

    bool time_valid = false;
    std::string clock_hhmm = "--:--";
    std::string date_label = "--/--";
    int year = 0;
    int month = 0;
    int day = 0;

    bool battery_valid = false;
    uint8_t battery_percent = 0;
    uint16_t battery_mv = 0;
    bool charging = false;

    uint8_t home_district = static_cast<uint8_t>(HkDistrictId::kYauTsimMong);
    HkLanguage language = HkLanguage::kTc;
    uint16_t refresh_interval_min = 15;
    uint16_t auto_cycle_sec = 60;
    bool alert_auto_jump = true;
    bool storm_fast_poll_active = false;
};

#endif  // HK_WEATHER_MODEL_H_
