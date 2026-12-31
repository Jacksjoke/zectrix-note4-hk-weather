#include "hko_client.h"

#include <strings.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hk_map_data.h"
#include "hk_weather_parser.h"

namespace {

constexpr char kTag[] = "hko_client";
constexpr size_t kMaxResponseBytes = 64 * 1024;
constexpr char kBaseUrl[] =
    "https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=";
constexpr char kOpenDataBaseUrl[] =
    "https://data.weather.gov.hk/weatherAPI/opendata/opendata.php?dataType=";
constexpr char kLiveTideCsvUrl[] =
    "https://data.weather.gov.hk/weatherAPI/hko_data/tide/ALL_en.csv";
constexpr char kTcListXmlUrl[] =
    "https://www.weather.gov.hk/wxinfo/currwx/tc_list.xml";

struct HkoHeaderCapture {
    std::string date_header;
};

esp_err_t HkoHttpEventHandler(esp_http_client_event_t* evt) {
    if (evt && evt->event_id == HTTP_EVENT_ON_HEADER && evt->user_data &&
        evt->header_key && evt->header_value) {
        if (strcasecmp(evt->header_key, "Date") == 0) {
            auto* cap = static_cast<HkoHeaderCapture*>(evt->user_data);
            cap->date_header = evt->header_value;
        }
    }
    return ESP_OK;
}

std::string MakeHkoUrl(const char* data_type, HkLanguage lang) {
    return std::string(kBaseUrl) + data_type +
           (lang == HkLanguage::kEn ? "&lang=en" : "&lang=tc");
}

std::string MakeDailyAstroUrl(const char* data_type, int year, int month, int day) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s%s&rformat=json&year=%d&month=%d&day=%d",
                  kOpenDataBaseUrl, data_type, year, month, day);
    return buf;
}

std::string MakeDailyTideUrl(const char* data_type, const char* station_code,
                             int year, int month, int day) {
    char buf[180];
    std::snprintf(buf, sizeof(buf), "%s%s&station=%s&rformat=json&year=%d&month=%d&day=%d",
                  kOpenDataBaseUrl, data_type, station_code, year, month, day);
    return buf;
}

}  // namespace

bool HkoClient::HttpGet(esp_http_client_handle_t* client_ptr, const char* url,
                        std::string* out_body, int64_t* out_date_epoch_utc,
                        int timeout_ms) {
    if (!client_ptr || !url || !out_body) return false;
    out_body->clear();

    auto reset_client = [&]() {
        if (*client_ptr != nullptr) {
            esp_http_client_close(*client_ptr);
            esp_http_client_cleanup(*client_ptr);
            *client_ptr = nullptr;
        }
    };

    HkoHeaderCapture* cap = nullptr;
    if (*client_ptr != nullptr) {
        esp_http_client_get_user_data(*client_ptr, reinterpret_cast<void**>(&cap));
    }
    std::vector<char> chunk(1024);

    for (int attempt = 0; attempt < 2; ++attempt) {
        if (*client_ptr == nullptr) {
            // Allocate capture struct only if caller didn't pre-attach one via FetchAll;
            // FetchAll always passes a valid client or lets HttpGet attach a persistent ctx.
            esp_http_client_config_t cfg = {};
            cfg.url = url;
            cfg.method = HTTP_METHOD_GET;
            cfg.timeout_ms = timeout_ms;
            cfg.buffer_size = 2048;
            cfg.buffer_size_tx = 1024;
            cfg.keep_alive_enable = true;
            cfg.keep_alive_idle = 15;
            cfg.keep_alive_interval = 5;
            cfg.keep_alive_count = 3;
            cfg.crt_bundle_attach = esp_crt_bundle_attach;
            cfg.user_agent = "ZectrixNote4-HKWeather/2.1";
            cfg.event_handler = HkoHttpEventHandler;
            cfg.user_data = cap;

            *client_ptr = esp_http_client_init(&cfg);
            if (*client_ptr == nullptr) {
                ESP_LOGE(kTag, "esp_http_client_init failed");
                return false;
            }
        } else {
            esp_http_client_set_timeout_ms(*client_ptr, timeout_ms);
            if (esp_http_client_set_url(*client_ptr, url) != ESP_OK) {
                reset_client();
                continue;
            }
        }

        if (cap) {
            cap->date_header.clear();
        }

        esp_err_t err = esp_http_client_open(*client_ptr, 0);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "HTTP open failed (try %d): %s (%s)",
                     attempt + 1, url, esp_err_to_name(err));
            reset_client();
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        const int64_t content_len = esp_http_client_fetch_headers(*client_ptr);
        const int status = esp_http_client_get_status_code(*client_ptr);
        if (status != 200) {
            ESP_LOGW(kTag, "HTTP status=%d for %s", status, url);
            reset_client();
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        if (out_date_epoch_utc && cap && !cap->date_header.empty()) {
            int64_t parsed_epoch = 0;
            if (hk_weather::ParseHttpDateUtc(cap->date_header, &parsed_epoch)) {
                *out_date_epoch_utc = parsed_epoch;
            }
        }

        if (content_len > 0 && static_cast<size_t>(content_len) < kMaxResponseBytes) {
            out_body->reserve(static_cast<size_t>(content_len));
        }

        bool read_ok = true;
        bool capped = false;
        while (true) {
            const int n = esp_http_client_read(*client_ptr, chunk.data(),
                                               static_cast<int>(chunk.size()));
            if (n < 0) {
                read_ok = false;
                break;
            }
            if (n == 0) {
                break;
            }
            if (out_body->size() + static_cast<size_t>(n) > kMaxResponseBytes) {
                ESP_LOGW(kTag, "Response capped at %u bytes: %s",
                         static_cast<unsigned>(kMaxResponseBytes), url);
                capped = true;
                break;
            }
            out_body->append(chunk.data(), static_cast<size_t>(n));
        }

        if (capped || !read_ok) {
            // Unread bytes or socket error: drop socket cleanly so next request starts fresh
            reset_client();
        }

        if (read_ok && !out_body->empty()) {
            ESP_LOGI(kTag, "Fetched %u bytes from %s",
                     static_cast<unsigned>(out_body->size()), url);
            return true;
        }
        out_body->clear();
        reset_client();
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    return false;
}

bool HkoClient::FetchAll(HkWeatherData* inout_data, HkLanguage lang,
                         int home_district,
                         bool check_tc_track,
                         int64_t* out_server_epoch_utc) {
    if (!inout_data) return false;
    if (out_server_epoch_utc) *out_server_epoch_utc = 0;

    // Heap-allocate staged HkWeatherData (~4 KB) to keep main task stack lean during TLS.
    auto staged = std::make_unique<HkWeatherData>(*inout_data);
    staged->last_error.clear();
    std::string body;
    int success_count = 0;
    int64_t latest_server_epoch = 0;

    // Persistent header-capture context owned by FetchAll across all Keep-Alive requests.
    HkoHeaderCapture header_cap;

    const std::string url_rhrread = MakeHkoUrl("rhrread", lang);
    const std::string url_flw = MakeHkoUrl("flw", lang);
    const std::string url_fnd = MakeHkoUrl("fnd", lang);
    const std::string url_warnsum = MakeHkoUrl("warnsum", lang);
    const std::string url_warninfo = MakeHkoUrl("warningInfo", lang);
    const std::string url_swt = MakeHkoUrl("swt", lang);

    // Pre-create one Keep-Alive HTTPS client with Date header capture attached.
    esp_http_client_config_t init_cfg = {};
    init_cfg.url = url_rhrread.c_str();
    init_cfg.method = HTTP_METHOD_GET;
    init_cfg.timeout_ms = 10000;
    init_cfg.buffer_size = 2048;
    init_cfg.buffer_size_tx = 1024;
    init_cfg.keep_alive_enable = true;
    init_cfg.keep_alive_idle = 15;
    init_cfg.keep_alive_interval = 5;
    init_cfg.keep_alive_count = 3;
    init_cfg.crt_bundle_attach = esp_crt_bundle_attach;
    init_cfg.user_agent = "ZectrixNote4-HKWeather/2.1";
    init_cfg.event_handler = HkoHttpEventHandler;
    init_cfg.user_data = &header_cap;
    esp_http_client_handle_t client = esp_http_client_init(&init_cfg);

    auto do_get = [&](const std::string& url, int timeout_ms = 10000) -> bool {
        if (client == nullptr) {
            init_cfg.url = url.c_str();
            init_cfg.timeout_ms = timeout_ms;
            client = esp_http_client_init(&init_cfg);
        }
        int64_t req_epoch = 0;
        const bool ok = HttpGet(&client, url.c_str(), &body, &req_epoch, timeout_ms);
        if (req_epoch > latest_server_epoch) {
            latest_server_epoch = req_epoch;
        }
        return ok;
    };

    if (do_get(url_rhrread) &&
        hk_weather::ParseRhrreadJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "rhrread fetch/parse failed");
    }

    if (do_get(url_flw) &&
        hk_weather::ParseFlwJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "flw fetch/parse failed");
    }

    if (do_get(url_fnd) &&
        hk_weather::ParseFndJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "fnd fetch/parse failed");
    }

    if (do_get(url_warnsum) &&
        hk_weather::ParseWarnsumJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warnsum fetch/parse failed");
    }

    if (do_get(url_warninfo) &&
        hk_weather::ParseWarningInfoJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warningInfo fetch/parse failed");
    }

    if (do_get(url_swt) &&
        hk_weather::ParseSwtJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "swt fetch/parse failed");
    }

    // Fetch real-time 5-minute measured tides across all 7 Hong Kong gauges (~270 B on same host)
    if (do_get(kLiveTideCsvUrl, 8000) &&
        hk_weather::ParseLiveTideCsv(body, &staged->astro_tide)) {
        ESP_LOGI(kTag, "HKO live tides updated (at %s)",
                 staged->astro_tide.live_update_time.c_str());
    } else {
        ESP_LOGW(kTag, "Live tide CSV fetch/parse failed");
    }

    // Fetch daily cached astronomy & tide schedules (SRS, MRS, HLT, HHOT) once per HKT day;
    // prefer exact HKO server clock for today's HKT date.
    int srs_y = 0, srs_m = 0, srs_d = 0;
    const std::time_t effective_now =
        (latest_server_epoch > 1700000000LL)
            ? static_cast<std::time_t>(latest_server_epoch)
            : std::time(nullptr);
    std::tm local_tm = {};
    localtime_r(&effective_now, &local_tm);
    if (local_tm.tm_year + 1900 >= 2024) {
        srs_y = local_tm.tm_year + 1900;
        srs_m = local_tm.tm_mon + 1;
        srs_d = local_tm.tm_mday;
    } else if (staged->rhrread_year >= 2024) {
        srs_y = staged->rhrread_year;
        srs_m = staged->rhrread_month;
        srs_d = staged->rhrread_day;
    }
    if (srs_y >= 2024) {
        if (!staged->sun_today.valid || !staged->sun_today.from_hko_api ||
            staged->sun_today.year != srs_y || staged->sun_today.month != srs_m ||
            staged->sun_today.day != srs_d) {
            const std::string url_srs = MakeDailyAstroUrl("SRS", srs_y, srs_m, srs_d);
            HkSunDay parsed_today;
            if (do_get(url_srs, 8000) &&
                hk_weather::ParseSrsJson(body, &parsed_today)) {
                staged->sun_today = std::move(parsed_today);
                ESP_LOGI(kTag, "HKO SRS today (%s): rise=%s noon=%s set=%s",
                         staged->sun_today.date_iso.c_str(),
                         staged->sun_today.sunrise_hhmm.c_str(),
                         staged->sun_today.transit_hhmm.c_str(),
                         staged->sun_today.sunset_hhmm.c_str());
            } else {
                ESP_LOGW(kTag, "SRS today fetch/parse failed; using NOAA HK fallback");
            }
        }
        int ty = 0, tm = 0, td = 0;
        hk_weather::OffsetCalendarDate(srs_y, srs_m, srs_d, 1, &ty, &tm, &td);
        if (!staged->sun_tomorrow.valid || !staged->sun_tomorrow.from_hko_api ||
            staged->sun_tomorrow.year != ty || staged->sun_tomorrow.month != tm ||
            staged->sun_tomorrow.day != td) {
            const std::string url_srs_tom = MakeDailyAstroUrl("SRS", ty, tm, td);
            HkSunDay parsed_tom;
            if (do_get(url_srs_tom, 8000) &&
                hk_weather::ParseSrsJson(body, &parsed_tom)) {
                staged->sun_tomorrow = std::move(parsed_tom);
            }
        }

        // Daily Moonrise / Moon Transit / Moonset (HKO MRS)
        auto& moon = staged->astro_tide.moon_today;
        if (!moon.valid || !moon.from_hko_api ||
            moon.year != srs_y || moon.month != srs_m || moon.day != srs_d) {
            const std::string url_mrs = MakeDailyAstroUrl("MRS", srs_y, srs_m, srs_d);
            HkMoonDay parsed_moon;
            if (do_get(url_mrs, 8000) &&
                hk_weather::ParseMrsJson(body, &parsed_moon)) {
                moon = std::move(parsed_moon);
                ESP_LOGI(kTag, "HKO MRS today (%s): rise=%s tran=%s set=%s",
                         moon.date_iso.c_str(),
                         moon.moonrise_hhmm.empty() ? "--" : moon.moonrise_hhmm.c_str(),
                         moon.transit_hhmm.empty() ? "--" : moon.transit_hhmm.c_str(),
                         moon.moonset_hhmm.empty() ? "--" : moon.moonset_hhmm.c_str());
            } else {
                ESP_LOGW(kTag, "MRS today fetch/parse failed; using Meeus lunar fallback");
            }
        }

        // Daily High/Low Tides (HLT) & Hourly Astronomical Tides (HHOT) for user's nearest station
        const int target_st = NearestTideStationForDistrict(home_district);
        const char* st_code = GetHkTideStationMeta(target_st).code;
        auto& td_out = staged->astro_tide;
        const bool tide_stale =
            (td_out.station_code != st_code ||
             td_out.tide_year != srs_y || td_out.tide_month != srs_m || td_out.tide_day != srs_d);
        if (tide_stale) {
            td_out.has_hlt = false;
            td_out.has_hhot = false;
            td_out.extreme_count = 0;
            td_out.station_index = target_st;
            td_out.station_code = st_code;
        }
        if (!td_out.has_hlt) {
            const std::string url_hlt = MakeDailyTideUrl("HLT", st_code, srs_y, srs_m, srs_d);
            if (do_get(url_hlt, 8000) &&
                hk_weather::ParseHltJson(body, st_code, srs_y, &td_out)) {
                ESP_LOGI(kTag, "HKO HLT %s (%04d-%02d-%02d): %d extrema",
                         st_code, srs_y, srs_m, srs_d, td_out.extreme_count);
            } else {
                ESP_LOGW(kTag, "HLT fetch/parse failed for %s", st_code);
            }
        }
        if (!td_out.has_hhot) {
            const std::string url_hhot = MakeDailyTideUrl("HHOT", st_code, srs_y, srs_m, srs_d);
            if (do_get(url_hhot, 8000) &&
                hk_weather::ParseHhotJson(body, st_code, srs_y, &td_out)) {
                ESP_LOGI(kTag, "HKO HHOT %s (%04d-%02d-%02d): 24 hourly heights loaded",
                         st_code, srs_y, srs_m, srs_d);
            } else {
                ESP_LOGW(kTag, "HHOT fetch/parse failed for %s", st_code);
            }
        }
    }

    if (client != nullptr) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        client = nullptr;
    }

    // Fetch HKO Tropical Cyclone Track XML (www.weather.gov.hk/wxinfo/currwx/tc_list.xml).
    // Battery-smart: checked every 3h when calm, or on EVERY sync when a storm/typhoon signal is active!
    const bool need_tc_check =
        check_tc_track || !staged->tc_track.checked ||
        !staged->tc_track.storms.empty() || staged->typhoon_signal > 0;
    if (need_tc_check) {
        esp_http_client_config_t tc_cfg = {};
        tc_cfg.url = kTcListXmlUrl;
        tc_cfg.method = HTTP_METHOD_GET;
        tc_cfg.timeout_ms = 8000;
        tc_cfg.buffer_size = 2048;
        tc_cfg.buffer_size_tx = 1024;
        tc_cfg.keep_alive_enable = true;
        tc_cfg.keep_alive_idle = 15;
        tc_cfg.keep_alive_interval = 5;
        tc_cfg.keep_alive_count = 3;
        tc_cfg.crt_bundle_attach = esp_crt_bundle_attach;
        tc_cfg.user_agent = "ZectrixNote4-HKWeather/2.1";
        esp_http_client_handle_t tc_client = esp_http_client_init(&tc_cfg);

        if (tc_client != nullptr) {
            std::vector<hk_weather::HkTcListEntry> tc_entries;
            if (HttpGet(&tc_client, kTcListXmlUrl, &body, nullptr, 8000) &&
                hk_weather::ParseTcListXml(body, &tc_entries)) {
                staged->tc_track.checked = true;
                char tbuf[12];
                std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d",
                              local_tm.tm_hour, local_tm.tm_min);
                if (local_tm.tm_year + 1900 >= 2024) {
                    staged->tc_track.check_time = tbuf;
                }
                std::vector<HkWeatherData::TcStorm> fetched_storms;
                const size_t max_storms = std::min<size_t>(tc_entries.size(), 2);
                for (size_t i = 0; i < max_storms; ++i) {
                    std::string url = tc_entries[i].track_url;
                    if (url.rfind("http://", 0) == 0) {
                        url = "https://" + url.substr(7);
                    }
                    if (url.rfind("https://", 0) != 0) continue;
                    HkWeatherData::TcStorm storm;
                    if (HttpGet(&tc_client, url.c_str(), &body, nullptr, 8000) &&
                        hk_weather::ParseTcTrackXml(body, tc_entries[i].id,
                                                    tc_entries[i].tc_name,
                                                    tc_entries[i].en_name, &storm)) {
                        fetched_storms.push_back(std::move(storm));
                    }
                }
                std::sort(fetched_storms.begin(), fetched_storms.end(),
                          [](const HkWeatherData::TcStorm& a, const HkWeatherData::TcStorm& b) {
                              return a.dist_hk_km < b.dist_hk_km;
                          });
                staged->tc_track.storms = std::move(fetched_storms);
                ESP_LOGI(kTag, "HKO TC track check done: %u active storm(s)",
                         static_cast<unsigned>(staged->tc_track.storms.size()));
            } else {
                ESP_LOGW(kTag, "HKO tc_list.xml fetch/parse failed");
            }
            if (tc_client != nullptr) {
                esp_http_client_close(tc_client);
                esp_http_client_cleanup(tc_client);
                tc_client = nullptr;
            }
        }
    }

    if (out_server_epoch_utc && latest_server_epoch > 1700000000LL) {
        *out_server_epoch_utc = latest_server_epoch;
    }

    if (success_count == 0) {
        inout_data->last_error = (lang == HkLanguage::kEn)
                                     ? "Unable to reach HKO Open Data server"
                                     : "無法連線至香港天文台伺服器";
        return false;
    }

    hk_weather::FinalizeWeatherData(staged.get());
    *inout_data = std::move(*staged);
    ESP_LOGI(kTag, "HKO sync complete (%d/6 feeds, lang=%s, rainstorm=%u, ts=%d, peak=%dmm, srv_ts=%lld)",
             success_count, lang == HkLanguage::kEn ? "en" : "tc",
             inout_data->rainstorm_level,
             inout_data->thunderstorm_active ? 1 : 0, inout_data->peak_rain_mm,
             static_cast<long long>(latest_server_epoch));
    return true;
}
