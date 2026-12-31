#include "hk_map_data.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace {

bool EqualsIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool ContainsIgnoreCase(const char* haystack, const char* needle) {
    if (!haystack || !needle || !*needle) return false;
    const size_t nlen = std::strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               std::tolower(static_cast<unsigned char>(p[i])) ==
                   std::tolower(static_cast<unsigned char>(needle[i]))) {
            ++i;
        }
        if (i == nlen) return true;
    }
    return false;
}

// 18 official districts of Hong Kong mapped to live HKO rhrread stations (TC + EN).
constexpr HkDistrictMeta kDistricts[kHkDistrictCount] = {
    // Hong Kong Island (港島)
    {HkDistrictId::kCentralWestern, "中西區", "中西", "中西區",
     "Central & Western", "C&W",
     HkRegionGroup::kHongKongIsland,
     "香港公園", "香港天文台", "跑馬地",
     "Hong Kong Park", "Hong Kong Observatory", "Happy Valley",
     114.146f, 22.281f, true, -38, -2},
    {HkDistrictId::kWanChai, "灣仔", "灣仔", "灣仔區",
     "Wan Chai", "WC",
     HkRegionGroup::kHongKongIsland,
     "跑馬地", "香港公園", "筲箕灣",
     "Happy Valley", "Hong Kong Park", "Shau Kei Wan",
     114.178f, 22.278f, false, 0, 0},
    {HkDistrictId::kEastern, "東區", "東區", "東區",
     "Eastern", "East",
     HkRegionGroup::kHongKongIsland,
     "筲箕灣", "跑馬地", "香港公園",
     "Shau Kei Wan", "Happy Valley", "Hong Kong Park",
     114.228f, 22.275f, true, 10, -2},
    {HkDistrictId::kSouthern, "南區", "南區", "南區",
     "Southern", "Sth",
     HkRegionGroup::kHongKongIsland,
     "黃竹坑", "赤柱", "香港公園",
     "Wong Chuk Hang", "Stanley", "Hong Kong Park",
     114.175f, 22.238f, true, 12, 12},

    // Kowloon (九龍)
    {HkDistrictId::kYauTsimMong, "油尖旺", "油尖", "油尖旺區",
     "Yau Tsim Mong", "YTM",
     HkRegionGroup::kKowloon,
     "香港天文台", "京士柏", "深水埗",
     "Hong Kong Observatory", "King's Park", "Sham Shui Po",
     114.169f, 22.307f, true, -42, -16},
    {HkDistrictId::kShamShuiPo, "深水埗", "深水", "深水埗區",
     "Sham Shui Po", "SSP",
     HkRegionGroup::kKowloon,
     "深水埗", "京士柏", "香港天文台",
     "Sham Shui Po", "King's Park", "Hong Kong Observatory",
     114.158f, 22.332f, false, 0, 0},
    {HkDistrictId::kKowloonCity, "九龍城", "九城", "九龍城區",
     "Kowloon City", "KC",
     HkRegionGroup::kKowloon,
     "九龍城", "啟德跑道公園", "京士柏",
     "Kowloon City", "Kai Tak Runway Park", "King's Park",
     114.190f, 22.326f, false, 0, 0},
    {HkDistrictId::kWongTaiSin, "黃大仙", "黃大", "黃大仙區",
     "Wong Tai Sin", "WTS",
     HkRegionGroup::kKowloon,
     "黃大仙", "九龍城", "沙田",
     "Wong Tai Sin", "Kowloon City", "Sha Tin",
     114.196f, 22.344f, false, 0, 0},
    {HkDistrictId::kKwunTong, "觀塘", "觀塘", "觀塘區",
     "Kwun Tong", "KT",
     HkRegionGroup::kKowloon,
     "觀塘", "啟德跑道公園", "將軍澳",
     "Kwun Tong", "Kai Tak Runway Park", "Tseung Kwan O",
     114.225f, 22.313f, true, 12, -14},

    // New Territories (新界)
    {HkDistrictId::kKwaiTsing, "葵青", "葵青", "葵青區",
     "Kwai Tsing", "KTs",
     HkRegionGroup::kNewTerritories,
     "青衣", "荃灣城門谷", "深水埗",
     "Tsing Yi", "Tsuen Wan Shing Mun Valley", "Sham Shui Po",
     114.106f, 22.351f, true, -38, 12},
    {HkDistrictId::kTsuenWan, "荃灣", "荃灣", "荃灣區",
     "Tsuen Wan", "TW",
     HkRegionGroup::kNewTerritories,
     "荃灣城門谷", "荃灣可觀", "青衣",
     "Tsuen Wan Shing Mun Valley", "Tsuen Wan Ho Koon", "Tsing Yi",
     114.116f, 22.378f, true, -18, -20},
    {HkDistrictId::kTuenMun, "屯門", "屯門", "屯門區",
     "Tuen Mun", "TM",
     HkRegionGroup::kNewTerritories,
     "屯門", "流浮山", "元朗公園",
     "Tuen Mun", "Lau Fau Shan", "Yuen Long Park",
     113.972f, 22.392f, true, -24, 10},
    {HkDistrictId::kYuenLong, "元朗", "元朗", "元朗區",
     "Yuen Long", "YL",
     HkRegionGroup::kNewTerritories,
     "元朗公園", "流浮山", "石崗",
     "Yuen Long Park", "Lau Fau Shan", "Shek Kong",
     114.032f, 22.448f, true, -18, -22},
    {HkDistrictId::kNorth, "北區", "北區", "北區",
     "North", "Nth",
     HkRegionGroup::kNewTerritories,
     "打鼓嶺", "大埔", "元朗公園",
     "Ta Kwu Ling", "Tai Po", "Yuen Long Park",
     114.148f, 22.512f, true, -14, -20},
    {HkDistrictId::kTaiPo, "大埔", "大埔", "大埔區",
     "Tai Po", "TP",
     HkRegionGroup::kNewTerritories,
     "大埔", "大美督", "沙田",
     "Tai Po", "Tai Mei Tuk", "Sha Tin",
     114.180f, 22.452f, true, 14, -18},
    {HkDistrictId::kShaTin, "沙田", "沙田", "沙田區",
     "Sha Tin", "ST",
     HkRegionGroup::kNewTerritories,
     "沙田", "九龍城", "大埔",
     "Sha Tin", "Kowloon City", "Tai Po",
     114.205f, 22.388f, true, 12, -16},
    {HkDistrictId::kSaiKung, "西貢", "西貢", "西貢區",
     "Sai Kung", "SK",
     HkRegionGroup::kNewTerritories,
     "西貢", "將軍澳", "沙田",
     "Sai Kung", "Tseung Kwan O", "Sha Tin",
     114.298f, 22.380f, true, 6, 12},

    // Islands (離島區)
    {HkDistrictId::kIslands, "離島區", "離島", "離島區",
     "Islands", "Isl",
     HkRegionGroup::kIslands,
     "長洲", "赤鱲角", "黃竹坑",
     "Cheung Chau", "Chek Lap Kok", "Wong Chuk Hang",
     113.950f, 22.262f, true, -22, 16},
};

// Simplified accurate WGS84 coastlines of Hong Kong.
constexpr HkGeoPoint kMainlandPoly[] = {
    {113.984f, 22.468f}, {114.012f, 22.487f}, {114.035f, 22.495f},
    {114.075f, 22.515f}, {114.113f, 22.528f}, {114.130f, 22.536f},
    {114.160f, 22.553f}, {114.185f, 22.556f}, {114.224f, 22.546f},
    {114.215f, 22.522f}, {114.262f, 22.528f}, {114.285f, 22.522f},
    {114.274f, 22.495f}, {114.250f, 22.482f}, {114.236f, 22.472f},
    {114.215f, 22.468f}, {114.212f, 22.455f}, {114.175f, 22.450f},
    {114.188f, 22.435f}, {114.210f, 22.426f}, {114.198f, 22.398f},
    {114.230f, 22.424f}, {114.245f, 22.430f}, {114.273f, 22.425f},
    {114.266f, 22.437f}, {114.298f, 22.458f}, {114.332f, 22.463f},
    {114.355f, 22.468f}, {114.365f, 22.432f}, {114.382f, 22.412f},
    {114.382f, 22.368f}, {114.352f, 22.353f}, {114.330f, 22.370f},
    {114.316f, 22.390f}, {114.274f, 22.382f}, {114.262f, 22.356f},
    {114.294f, 22.334f}, {114.304f, 22.290f}, {114.292f, 22.268f},
    {114.273f, 22.288f}, {114.260f, 22.312f}, {114.252f, 22.303f},
    {114.237f, 22.288f}, {114.234f, 22.297f}, {114.217f, 22.309f},
    {114.204f, 22.318f}, {114.191f, 22.316f}, {114.188f, 22.303f},
    {114.178f, 22.296f}, {114.169f, 22.294f}, {114.157f, 22.301f},
    {114.158f, 22.318f}, {114.142f, 22.323f}, {114.122f, 22.337f},
    {114.118f, 22.356f}, {114.108f, 22.371f}, {114.075f, 22.368f},
    {114.060f, 22.366f}, {114.022f, 22.361f}, {113.992f, 22.370f},
    {113.972f, 22.376f}, {113.956f, 22.371f}, {113.930f, 22.374f},
    {113.920f, 22.392f}, {113.905f, 22.411f}, {113.930f, 22.435f},
    {113.952f, 22.452f},
};

constexpr HkGeoPoint kHkIslandPoly[] = {
    {114.122f, 22.282f}, {114.140f, 22.288f}, {114.158f, 22.285f},
    {114.174f, 22.282f}, {114.186f, 22.284f}, {114.200f, 22.293f},
    {114.212f, 22.290f}, {114.228f, 22.282f}, {114.243f, 22.270f},
    {114.253f, 22.265f}, {114.249f, 22.244f}, {114.254f, 22.226f},
    {114.260f, 22.208f}, {114.236f, 22.215f}, {114.228f, 22.230f},
    {114.215f, 22.212f}, {114.202f, 22.215f}, {114.195f, 22.235f},
    {114.180f, 22.243f}, {114.170f, 22.236f}, {114.152f, 22.238f},
    {114.148f, 22.248f}, {114.134f, 22.250f}, {114.128f, 22.260f},
    {114.118f, 22.275f},
};

constexpr HkGeoPoint kLantauPoly[] = {
    {113.858f, 22.255f}, {113.902f, 22.288f}, {113.942f, 22.292f},
    {113.980f, 22.312f}, {114.028f, 22.332f}, {114.045f, 22.312f},
    {114.018f, 22.295f}, {114.002f, 22.264f}, {114.008f, 22.235f},
    {113.975f, 22.238f}, {113.950f, 22.232f}, {113.930f, 22.225f},
    {113.914f, 22.218f}, {113.890f, 22.218f}, {113.848f, 22.196f},
    {113.848f, 22.232f},
};

constexpr HkGeoPoint kAirportPoly[] = {
    {113.895f, 22.306f}, {113.935f, 22.320f}, {113.944f, 22.306f},
    {113.908f, 22.296f},
};

constexpr HkGeoPoint kTsingYiPoly[] = {
    {114.084f, 22.352f}, {114.104f, 22.362f}, {114.112f, 22.345f},
    {114.103f, 22.330f}, {114.082f, 22.338f},
};

constexpr HkGeoPoint kLammaPoly[] = {
    {114.108f, 22.226f}, {114.122f, 22.233f}, {114.140f, 22.210f},
    {114.132f, 22.185f}, {114.115f, 22.192f}, {114.106f, 22.212f},
};

constexpr HkGeoPoint kCheungChauPoly[] = {
    {114.022f, 22.218f}, {114.036f, 22.221f}, {114.037f, 22.202f},
    {114.021f, 22.198f},
};

constexpr HkGeoPoint kPengChauPoly[] = {
    {114.038f, 22.290f}, {114.048f, 22.290f}, {114.048f, 22.281f},
    {114.038f, 22.281f},
};

constexpr HkGeoPoint kTapMunPoly[] = {
    {114.355f, 22.480f}, {114.370f, 22.478f}, {114.366f, 22.466f},
    {114.354f, 22.468f},
};

constexpr HkGeoPoint kTungLungPoly[] = {
    {114.284f, 22.260f}, {114.296f, 22.258f}, {114.294f, 22.246f},
    {114.283f, 22.248f},
};

constexpr HkGeoPoint kPoToiPoly[] = {
    {114.252f, 22.172f}, {114.270f, 22.170f}, {114.265f, 22.159f},
    {114.249f, 22.162f},
};

constexpr HkGeoPolygon kCoastPolygons[] = {
    {kMainlandPoly, sizeof(kMainlandPoly) / sizeof(kMainlandPoly[0]), true},
    {kHkIslandPoly, sizeof(kHkIslandPoly) / sizeof(kHkIslandPoly[0]), true},
    {kLantauPoly, sizeof(kLantauPoly) / sizeof(kLantauPoly[0]), true},
    {kAirportPoly, sizeof(kAirportPoly) / sizeof(kAirportPoly[0]), true},
    {kTsingYiPoly, sizeof(kTsingYiPoly) / sizeof(kTsingYiPoly[0]), true},
    {kLammaPoly, sizeof(kLammaPoly) / sizeof(kLammaPoly[0]), true},
    {kCheungChauPoly, sizeof(kCheungChauPoly) / sizeof(kCheungChauPoly[0]), true},
    {kPengChauPoly, sizeof(kPengChauPoly) / sizeof(kPengChauPoly[0]), true},
    {kTapMunPoly, sizeof(kTapMunPoly) / sizeof(kTapMunPoly[0]), true},
    {kTungLungPoly, sizeof(kTungLungPoly) / sizeof(kTungLungPoly[0]), true},
    {kPoToiPoly, sizeof(kPoToiPoly) / sizeof(kPoToiPoly[0]), true},
};

// All 7 Hong Kong Observatory real-time + astronomical (HLT/HHOT/ALL_en.csv) tide stations.
constexpr HkTideStationMeta kTideStations[kHkTideStationCount] = {
    {"QUB", "鰂魚涌", "Quarry Bay", "Quarry Bay"},
    {"TPK", "大埔滘", "Tai Po Kau", "Tai Po Kau"},
    {"TMW", "大廟灣", "Tai Miu Wan", "Tai Miu Wan"},
    {"TBT", "尖鼻咀", "Tsim Bei Tsui", "Tsim Bei Tsui"},
    {"SPW", "石壁",   "Shek Pik", "Shek Pik"},
    {"TAO", "大澳",   "Tai O", "Tai O"},
    {"WAG", "橫瀾島", "Waglan Island", "Waglan Isl."},
};

// Simplified accurate WGS84 regional coastlines for South China Sea & Western North Pacific
// (Page 5 Storm Track Map: ~102E..136E, 10N..30N).
constexpr HkGeoPoint kSouthChinaMainlandPoly[] = {
    {102.0f, 32.0f}, {122.0f, 32.0f},
    // Zhejiang / Fujian coast descending south-west
    {121.8f, 30.0f}, {121.9f, 28.8f}, {120.7f, 27.6f}, {119.6f, 26.0f},
    {119.1f, 25.0f}, {118.1f, 24.4f}, {117.3f, 23.6f},
    // Guangdong coast (Shantou -> Shanwei -> Hong Kong -> Macau -> Zhanjiang -> Leizhou)
    {116.7f, 23.3f}, {115.4f, 22.8f}, {114.6f, 22.6f}, {114.2f, 22.3f},
    {113.5f, 22.2f}, {112.9f, 21.8f}, {111.9f, 21.5f}, {110.9f, 21.4f},
    {110.4f, 20.9f}, {110.0f, 20.2f}, {109.7f, 20.7f}, {109.1f, 21.5f},
    // Guangxi & Vietnam coast descending to central Vietnam
    {108.0f, 21.5f}, {106.7f, 20.8f}, {105.9f, 19.6f}, {106.4f, 18.0f},
    {107.6f, 16.5f}, {108.9f, 15.2f}, {109.3f, 13.0f}, {109.0f, 11.2f},
    {106.8f, 10.2f}, {104.8f, 8.6f}, {102.0f, 8.6f},
};

constexpr HkGeoPoint kHainanPoly[] = {
    {109.2f, 19.9f}, {110.2f, 20.1f}, {111.0f, 19.7f}, {110.6f, 18.8f},
    {109.6f, 18.2f}, {108.7f, 18.5f}, {108.6f, 19.2f},
};

constexpr HkGeoPoint kTaiwanPoly[] = {
    {121.5f, 25.3f}, {122.0f, 25.0f}, {121.7f, 24.0f}, {121.3f, 22.8f},
    {120.8f, 21.9f}, {120.2f, 22.7f}, {120.1f, 23.6f}, {120.5f, 24.5f},
    {121.0f, 25.1f},
};

constexpr HkGeoPoint kLuzonPoly[] = {
    {120.6f, 18.5f}, {122.2f, 18.4f}, {122.5f, 17.0f}, {121.6f, 15.8f},
    {122.3f, 14.3f}, {123.8f, 13.7f}, {124.1f, 12.6f}, {123.2f, 12.8f},
    {122.0f, 13.8f}, {120.9f, 13.7f}, {120.1f, 14.8f}, {119.8f, 16.2f},
    {120.3f, 17.3f},
};

constexpr HkGeoPoint kVisayasPoly[] = {
    {121.8f, 12.0f}, {123.2f, 11.7f}, {125.4f, 12.1f}, {125.8f, 10.8f},
    {124.2f, 10.0f}, {122.6f, 9.6f}, {121.9f, 10.7f},
};

constexpr HkGeoPoint kOkinawaPoly[] = {
    {127.7f, 26.1f}, {128.3f, 26.8f}, {128.0f, 26.9f}, {127.6f, 26.3f},
};

constexpr HkGeoPolygon kScsPolygons[] = {
    {kSouthChinaMainlandPoly, sizeof(kSouthChinaMainlandPoly) / sizeof(kSouthChinaMainlandPoly[0]), true},
    {kHainanPoly, sizeof(kHainanPoly) / sizeof(kHainanPoly[0]), true},
    {kTaiwanPoly, sizeof(kTaiwanPoly) / sizeof(kTaiwanPoly[0]), true},
    {kLuzonPoly, sizeof(kLuzonPoly) / sizeof(kLuzonPoly[0]), true},
    {kVisayasPoly, sizeof(kVisayasPoly) / sizeof(kVisayasPoly[0]), true},
    {kOkinawaPoly, sizeof(kOkinawaPoly) / sizeof(kOkinawaPoly[0]), true},
};

}  // namespace

const HkTideStationMeta& GetHkTideStationMeta(int index) {
    const int clamped = std::clamp(index, 0, kHkTideStationCount - 1);
    return kTideStations[clamped];
}

int FindHkTideStationByNameOrCode(const char* name_or_code) {
    if (!name_or_code || name_or_code[0] == '\0') return -1;
    for (int i = 0; i < kHkTideStationCount; ++i) {
        if (EqualsIgnoreCase(name_or_code, kTideStations[i].code) ||
            EqualsIgnoreCase(name_or_code, kTideStations[i].en_name) ||
            std::strcmp(name_or_code, kTideStations[i].tc_name) == 0) {
            return i;
        }
    }
    for (int i = 0; i < kHkTideStationCount; ++i) {
        if (ContainsIgnoreCase(name_or_code, kTideStations[i].en_name) ||
            std::strstr(name_or_code, kTideStations[i].tc_name) != nullptr) {
            return i;
        }
    }
    return -1;
}

int NearestTideStationForDistrict(int district_index) {
    switch (static_cast<HkDistrictId>(std::clamp(district_index, 0, kHkDistrictCount - 1))) {
        case HkDistrictId::kNorth:
        case HkDistrictId::kTaiPo:
        case HkDistrictId::kShaTin:
            return 1;  // TPK 大埔滘 (Tolo Harbour)
        case HkDistrictId::kSaiKung:
            return 2;  // TMW 大廟灣
        case HkDistrictId::kTuenMun:
        case HkDistrictId::kYuenLong:
            return 3;  // TBT 尖鼻咀 (Deep Bay)
        case HkDistrictId::kIslands:
            return 5;  // TAO 大澳
        default:
            return 0;  // QUB 鰂魚涌 (Victoria Harbour reference)
    }
}

const HkDistrictMeta& GetHkDistrictMeta(int index) {
    const int clamped = std::clamp(index, 0, kHkDistrictCount - 1);
    return kDistricts[clamped];
}

int FindHkDistrictByName(const char* name) {
    if (name == nullptr || name[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < kHkDistrictCount; ++i) {
        if (std::strcmp(name, kDistricts[i].hko_name) == 0 ||
            std::strcmp(name, kDistricts[i].alt_name) == 0 ||
            std::strcmp(name, kDistricts[i].short_name) == 0 ||
            EqualsIgnoreCase(name, kDistricts[i].en_name)) {
            return i;
        }
    }
    // Special English alias for "Central and Western District" / "Central & Western District"
    if (ContainsIgnoreCase(name, "Central") && ContainsIgnoreCase(name, "Western")) {
        return static_cast<int>(HkDistrictId::kCentralWestern);
    }
    // Partial substring match fallback for names like "葵青區", "North District", "Eastern District"
    for (int i = 0; i < kHkDistrictCount; ++i) {
        if (std::strstr(name, kDistricts[i].hko_name) != nullptr ||
            std::strstr(kDistricts[i].hko_name, name) != nullptr ||
            ContainsIgnoreCase(name, kDistricts[i].en_name)) {
            return i;
        }
    }
    return -1;
}

const HkGeoPolygon* GetHkCoastPolygons(size_t* count) {
    if (count != nullptr) {
        *count = sizeof(kCoastPolygons) / sizeof(kCoastPolygons[0]);
    }
    return kCoastPolygons;
}

const HkGeoPolygon* GetScsCoastPolygons(size_t* count) {
    if (count != nullptr) {
        *count = sizeof(kScsPolygons) / sizeof(kScsPolygons[0]);
    }
    return kScsPolygons;
}

void ProjectGeoPoint(const HkMapViewport& vp, float lon, float lat,
                     int* out_x, int* out_y) {
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    const float mid_lat = 0.5f * (vp.lat_min + vp.lat_max);
    const float lon_scale = std::max(0.5f, std::cos(mid_lat * kDeg2Rad));
    const float geo_w = std::max(0.01f, (vp.lon_max - vp.lon_min) * lon_scale);
    const float geo_h = std::max(0.01f, vp.lat_max - vp.lat_min);
    const float sx = static_cast<float>(vp.width - 1) / geo_w;
    const float sy = static_cast<float>(vp.height - 1) / geo_h;
    const float scale = std::min(sx, sy);

    const float used_w = geo_w * scale;
    const float used_h = geo_h * scale;
    const float off_x = vp.x + (vp.width - used_w) * 0.5f;
    const float off_y = vp.y + (vp.height - used_h) * 0.5f;

    const float px = off_x + (lon - vp.lon_min) * lon_scale * scale;
    const float py = off_y + (vp.lat_max - lat) * scale;
    if (out_x) *out_x = static_cast<int>(std::lround(px));
    if (out_y) *out_y = static_cast<int>(std::lround(py));
}

int DistanceKmFromHk(float lat, float lon) {
    constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;
    constexpr double kEarthKm = 6371.0;
    constexpr double kHkLat = 22.3019 * kDeg2Rad;
    constexpr double kHkLon = 114.1742 * kDeg2Rad;
    const double lat2 = static_cast<double>(lat) * kDeg2Rad;
    const double lon2 = static_cast<double>(lon) * kDeg2Rad;
    const double dlat = lat2 - kHkLat;
    const double dlon = lon2 - kHkLon;
    const double a = std::sin(dlat * 0.5) * std::sin(dlat * 0.5) +
                     std::cos(kHkLat) * std::cos(lat2) *
                         std::sin(dlon * 0.5) * std::sin(dlon * 0.5);
    const double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(std::max(0.0, 1.0 - a)));
    return static_cast<int>(std::lround(kEarthKm * c));
}

float BearingDegFromHk(float lat, float lon) {
    constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;
    constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
    constexpr double kHkLat = 22.3019 * kDeg2Rad;
    constexpr double kHkLon = 114.1742 * kDeg2Rad;
    const double lat2 = static_cast<double>(lat) * kDeg2Rad;
    const double lon2 = static_cast<double>(lon) * kDeg2Rad;
    const double dlon = lon2 - kHkLon;
    const double y = std::sin(dlon) * std::cos(lat2);
    const double x = std::cos(kHkLat) * std::sin(lat2) -
                     std::sin(kHkLat) * std::cos(lat2) * std::cos(dlon);
    double brg = std::fmod(std::atan2(y, x) * kRad2Deg + 360.0, 360.0);
    return static_cast<float>(brg);
}

const char* CompassDirectionLabel(float bearing_deg, HkLanguage lang) {
    static constexpr const char* kTc[8] = {
        "以北", "東北", "以東", "東南", "以南", "西南", "以西", "西北",
    };
    static constexpr const char* kEn[8] = {
        "N", "NE", "E", "SE", "S", "SW", "W", "NW",
    };
    double d = std::fmod(static_cast<double>(bearing_deg), 360.0);
    if (d < 0.0) d += 360.0;
    const int idx = static_cast<int>(std::floor((d + 22.5) / 45.0)) % 8;
    return (lang == HkLanguage::kEn) ? kEn[idx] : kTc[idx];
}

void ProjectHkPoint(const HkMapViewport& vp, float lon, float lat,
                    int* out_x, int* out_y) {
    // At 22.35N, cos(lat) ~= 0.9249 so 1 deg lon ~= 0.925 * 1 deg lat.
    constexpr float kLonScale = 0.925f;
    const float geo_w = (vp.lon_max - vp.lon_min) * kLonScale;
    const float geo_h = (vp.lat_max - vp.lat_min);
    const float sx = static_cast<float>(vp.width - 1) / geo_w;
    const float sy = static_cast<float>(vp.height - 1) / geo_h;
    const float scale = std::min(sx, sy);

    const float used_w = geo_w * scale;
    const float used_h = geo_h * scale;
    const float off_x = vp.x + (vp.width - used_w) * 0.5f;
    const float off_y = vp.y + (vp.height - used_h) * 0.5f;

    const float px = off_x + (lon - vp.lon_min) * kLonScale * scale;
    const float py = off_y + (vp.lat_max - lat) * scale;
    if (out_x) *out_x = static_cast<int>(std::lround(px));
    if (out_y) *out_y = static_cast<int>(std::lround(py));
}
