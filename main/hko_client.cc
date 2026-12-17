#include "hko_client.h"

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
#include "hk_weather_parser.h"

namespace {

constexpr char kTag[] = "hko_client";
constexpr size_t kMaxResponseBytes = 64 * 1024;
constexpr char kBaseUrl[] =
    "https://data.weather.gov.hk/weatherAPI/opendata/weather.php?dataType=";
constexpr char kSrsBaseUrl[] =
    "https://data.weather.gov.hk/weatherAPI/opendata/opendata.php?dataType=SRS&rformat=json";

std::string MakeHkoUrl(const char* data_type, HkLanguage lang) {
    return std::string(kBaseUrl) + data_type +
           (lang == HkLanguage::kEn ? "&lang=en" : "&lang=tc");
}

std::string MakeSrsUrl(int year, int month, int day) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s&year=%d&month=%d&day=%d",
                  kSrsBaseUrl, year, month, day);
    return buf;
}

}  // namespace

bool HkoClient::HttpGet(esp_http_client_handle_t* client_ptr, const char* url,
                        std::string* out_body, int timeout_ms) {
    if (!client_ptr || !url || !out_body) return false;
    out_body->clear();

    auto reset_client = [&]() {
        if (*client_ptr != nullptr) {
            esp_http_client_close(*client_ptr);
            esp_http_client_cleanup(*client_ptr);
            *client_ptr = nullptr;
        }
    };

    std::vector<char> chunk(1024);

    for (int attempt = 0; attempt < 2; ++attempt) {
        if (*client_ptr == nullptr) {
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
            cfg.user_agent = "ZectrixNote4-HKWeather/2.0";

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

bool HkoClient::FetchAll(HkWeatherData* inout_data, HkLanguage lang) {
    if (!inout_data) return false;

    // Heap-allocate staged HkWeatherData (~4 KB) to keep main task stack lean during TLS.
    auto staged = std::make_unique<HkWeatherData>(*inout_data);
    staged->last_error.clear();
    std::string body;
    int success_count = 0;

    // Reuse one Keep-Alive HTTPS connection to data.weather.gov.hk across all feeds
    // to avoid 5-7 redundant TLS handshakes and cut Wi-Fi active time by ~3-4x.
    esp_http_client_handle_t client = nullptr;

    const std::string url_rhrread = MakeHkoUrl("rhrread", lang);
    const std::string url_flw = MakeHkoUrl("flw", lang);
    const std::string url_fnd = MakeHkoUrl("fnd", lang);
    const std::string url_warnsum = MakeHkoUrl("warnsum", lang);
    const std::string url_warninfo = MakeHkoUrl("warningInfo", lang);
    const std::string url_swt = MakeHkoUrl("swt", lang);

    if (HttpGet(&client, url_rhrread.c_str(), &body) &&
        hk_weather::ParseRhrreadJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "rhrread fetch/parse failed");
    }

    if (HttpGet(&client, url_flw.c_str(), &body) &&
        hk_weather::ParseFlwJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "flw fetch/parse failed");
    }

    if (HttpGet(&client, url_fnd.c_str(), &body) &&
        hk_weather::ParseFndJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "fnd fetch/parse failed");
    }

    if (HttpGet(&client, url_warnsum.c_str(), &body) &&
        hk_weather::ParseWarnsumJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warnsum fetch/parse failed");
    }

    if (HttpGet(&client, url_warninfo.c_str(), &body) &&
        hk_weather::ParseWarningInfoJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warningInfo fetch/parse failed");
    }

    if (HttpGet(&client, url_swt.c_str(), &body) &&
        hk_weather::ParseSwtJson(body, staged.get())) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "swt fetch/parse failed");
    }

    // Fetch official HKO SRS (Sunrise, Sun Transit, Sunset) for today & tomorrow
    // once per Hong Kong calendar day; falls back cleanly to NOAA HK calculation if offline.
    int srs_y = 0, srs_m = 0, srs_d = 0;
    const std::time_t now = std::time(nullptr);
    std::tm local_tm = {};
    localtime_r(&now, &local_tm);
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
            const std::string url_srs = MakeSrsUrl(srs_y, srs_m, srs_d);
            HkSunDay parsed_today;
            if (HttpGet(&client, url_srs.c_str(), &body, 8000) &&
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
            const std::string url_srs_tom = MakeSrsUrl(ty, tm, td);
            HkSunDay parsed_tom;
            if (HttpGet(&client, url_srs_tom.c_str(), &body, 8000) &&
                hk_weather::ParseSrsJson(body, &parsed_tom)) {
                staged->sun_tomorrow = std::move(parsed_tom);
            }
        }
    }

    if (client != nullptr) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        client = nullptr;
    }

    if (success_count == 0) {
        inout_data->last_error = (lang == HkLanguage::kEn)
                                     ? "Unable to reach HKO Open Data server"
                                     : "無法連線至香港天文台伺服器";
        return false;
    }

    hk_weather::FinalizeWeatherData(staged.get());
    *inout_data = std::move(*staged);
    ESP_LOGI(kTag, "HKO sync complete (%d/6 feeds, lang=%s, rainstorm=%u, ts=%d, peak=%dmm)",
             success_count, lang == HkLanguage::kEn ? "en" : "tc",
             inout_data->rainstorm_level,
             inout_data->thunderstorm_active ? 1 : 0, inout_data->peak_rain_mm);
    return true;
}
