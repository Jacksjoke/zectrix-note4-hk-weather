#ifndef HK_MAP_DATA_H_
#define HK_MAP_DATA_H_

#include <cstddef>
#include <cstdint>

#include "hk_weather_model.h"

struct HkGeoPoint {
    float lon;
    float lat;
};

struct HkGeoPolygon {
    const HkGeoPoint* points;
    size_t count;
    bool filled;
};

struct HkDistrictMeta {
    HkDistrictId id;
    const char* hko_name;         // Exact HKO TC rainfall "place" name
    const char* short_name;       // 2-char compact TC label for map/sidebar
    const char* alt_name;         // Full TC name with 區 if different
    const char* en_name;          // Official HKO EN district name
    const char* en_short;         // Compact EN label (2-4 chars) for map pills
    HkRegionGroup region;
    const char* temp_station_1;   // Primary HKO TC temperature station
    const char* temp_station_2;   // Secondary TC fallback station
    const char* temp_station_3;   // Tertiary TC fallback station
    const char* en_station_1;     // Primary HKO EN temperature station
    const char* en_station_2;     // Secondary EN fallback station
    const char* en_station_3;     // Tertiary EN fallback station
    float lon;                    // Geographic centroid longitude
    float lat;                    // Geographic centroid latitude
    bool show_on_compact_map;     // True for spatially well-separated map pins
    int8_t label_dx;              // Pixel offset for map callout relative to pin
    int8_t label_dy;
};

const HkDistrictMeta& GetHkDistrictMeta(int index);
int FindHkDistrictByName(const char* name);

inline const char* DistrictDisplayName(const HkDistrictMeta& m, HkLanguage lang) {
    return (lang == HkLanguage::kEn) ? m.en_name : m.hko_name;
}

inline const char* DistrictShortName(const HkDistrictMeta& m, HkLanguage lang) {
    return (lang == HkLanguage::kEn) ? m.en_short : m.short_name;
}

inline const char* DistrictPrimaryStation(const HkDistrictMeta& m, HkLanguage lang) {
    return (lang == HkLanguage::kEn) ? m.en_station_1 : m.temp_station_1;
}

inline const char* DistrictSecondaryStation(const HkDistrictMeta& m, HkLanguage lang) {
    return (lang == HkLanguage::kEn) ? m.en_station_2 : m.temp_station_2;
}

inline const char* DistrictDisplayName(int idx, HkLanguage lang) {
    return DistrictDisplayName(GetHkDistrictMeta(idx), lang);
}

inline const char* DistrictShortName(int idx, HkLanguage lang) {
    return DistrictShortName(GetHkDistrictMeta(idx), lang);
}

inline const char* DistrictPrimaryStation(int idx, HkLanguage lang) {
    return DistrictPrimaryStation(GetHkDistrictMeta(idx), lang);
}

inline const char* DistrictSecondaryStation(int idx, HkLanguage lang) {
    return DistrictSecondaryStation(GetHkDistrictMeta(idx), lang);
}

// Real-time + astronomical Hong Kong Observatory tide gauge stations (ALL_en.csv / HLT / HHOT).
struct HkTideStationMeta {
    const char* code;      // e.g. "QUB"
    const char* tc_name;   // e.g. "鰂魚涌"
    const char* en_name;   // e.g. "Quarry Bay"
    const char* en_short;  // e.g. "Quarry Bay"
};

const HkTideStationMeta& GetHkTideStationMeta(int index);
int FindHkTideStationByNameOrCode(const char* name_or_code);
int NearestTideStationForDistrict(int district_index);

inline const char* TideStationName(int index, HkLanguage lang) {
    const auto& m = GetHkTideStationMeta(index);
    return (lang == HkLanguage::kEn) ? m.en_name : m.tc_name;
}

// Coastline polygons of Hong Kong (NT+Kowloon, HK Island, Lantau, Airport,
// Tsing Yi, Lamma, Cheung Chau, Peng Chau, Tap Mun, Tung Lung Chau, Po Toi).
const HkGeoPolygon* GetHkCoastPolygons(size_t* count);

// Regional South China Sea & Western North Pacific coastlines for Page 5 Storm Track Map
// (South China/Vietnam mainland, Hainan Island, Taiwan, Luzon/Northern Philippines).
const HkGeoPolygon* GetScsCoastPolygons(size_t* count);

// Project WGS84 (lon, lat) into a pixel bounding box while preserving regional aspect ratio.
struct HkMapViewport {
    int x;
    int y;
    int width;
    int height;
    float lon_min = 113.830f;
    float lon_max = 114.410f;
    float lat_min = 22.155f;
    float lat_max = 22.568f;
};

void ProjectGeoPoint(const HkMapViewport& vp, float lon, float lat,
                     int* out_x, int* out_y);
// Great-circle distance (km) and azimuth bearing (deg, 0=N, 90=E) from Hong Kong (22.3019N, 114.1742E).
int DistanceKmFromHk(float lat, float lon);
float BearingDegFromHk(float lat, float lon);
const char* CompassDirectionLabel(float bearing_deg, HkLanguage lang = HkLanguage::kTc);

void ProjectHkPoint(const HkMapViewport& vp, float lon, float lat,
                    int* out_x, int* out_y);

#endif  // HK_MAP_DATA_H_
