#include "hko_client.h"

#include <cstring>
#include <string>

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

std::string MakeHkoUrl(const char* data_type, HkLanguage lang) {
    return std::string(kBaseUrl) + data_type +
           (lang == HkLanguage::kEn ? "&lang=en" : "&lang=tc");
}

}  // namespace

bool HkoClient::HttpGet(const char* url, std::string* out_body, int timeout_ms) {
    if (!url || !out_body) return false;
    out_body->clear();

    for (int attempt = 0; attempt < 2; ++attempt) {
        esp_http_client_config_t cfg = {};
        cfg.url = url;
        cfg.method = HTTP_METHOD_GET;
        cfg.timeout_ms = timeout_ms;
        cfg.buffer_size = 2048;
        cfg.buffer_size_tx = 1024;
        cfg.crt_bundle_attach = esp_crt_bundle_attach;
        cfg.user_agent = "ZectrixNote4-HKWeather/1.0";

        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (!client) {
            ESP_LOGE(kTag, "esp_http_client_init failed");
            return false;
        }

        esp_err_t err = esp_http_client_open(client, 0);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "HTTP open failed (try %d): %s (%s)",
                     attempt + 1, url, esp_err_to_name(err));
            esp_http_client_cleanup(client);
            vTaskDelay(pdMS_TO_TICKS(300));
            continue;
        }

        const int64_t content_len = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        if (status != 200) {
            ESP_LOGW(kTag, "HTTP status=%d for %s", status, url);
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            vTaskDelay(pdMS_TO_TICKS(300));
            continue;
        }

        if (content_len > 0 && static_cast<size_t>(content_len) < kMaxResponseBytes) {
            out_body->reserve(static_cast<size_t>(content_len));
        }

        char chunk[1024];
        bool read_ok = true;
        while (true) {
            const int n = esp_http_client_read(client, chunk, sizeof(chunk));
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
                break;
            }
            out_body->append(chunk, static_cast<size_t>(n));
        }

        esp_http_client_close(client);
        esp_http_client_cleanup(client);

        if (read_ok && !out_body->empty()) {
            ESP_LOGI(kTag, "Fetched %u bytes from %s",
                     static_cast<unsigned>(out_body->size()), url);
            return true;
        }
        out_body->clear();
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    return false;
}

bool HkoClient::FetchAll(HkWeatherData* inout_data, HkLanguage lang) {
    if (!inout_data) return false;

    HkWeatherData staged = *inout_data;
    staged.last_error.clear();
    std::string body;
    int success_count = 0;

    const std::string url_rhrread = MakeHkoUrl("rhrread", lang);
    const std::string url_flw = MakeHkoUrl("flw", lang);
    const std::string url_fnd = MakeHkoUrl("fnd", lang);
    const std::string url_warnsum = MakeHkoUrl("warnsum", lang);
    const std::string url_warninfo = MakeHkoUrl("warningInfo", lang);
    const std::string url_swt = MakeHkoUrl("swt", lang);

    if (HttpGet(url_rhrread.c_str(), &body) && hk_weather::ParseRhrreadJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "rhrread fetch/parse failed");
    }

    if (HttpGet(url_flw.c_str(), &body) && hk_weather::ParseFlwJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "flw fetch/parse failed");
    }

    if (HttpGet(url_fnd.c_str(), &body) && hk_weather::ParseFndJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "fnd fetch/parse failed");
    }

    if (HttpGet(url_warnsum.c_str(), &body) && hk_weather::ParseWarnsumJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warnsum fetch/parse failed");
    }

    if (HttpGet(url_warninfo.c_str(), &body) && hk_weather::ParseWarningInfoJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "warningInfo fetch/parse failed");
    }

    if (HttpGet(url_swt.c_str(), &body) && hk_weather::ParseSwtJson(body, &staged)) {
        ++success_count;
    } else {
        ESP_LOGW(kTag, "swt fetch/parse failed");
    }

    if (success_count == 0) {
        inout_data->last_error = (lang == HkLanguage::kEn)
                                     ? "Unable to reach HKO Open Data server"
                                     : "無法連線至香港天文台伺服器";
        return false;
    }

    hk_weather::FinalizeWeatherData(&staged);
    *inout_data = std::move(staged);
    ESP_LOGI(kTag, "HKO sync complete (%d/6 feeds, lang=%s, rainstorm=%u, ts=%d, peak=%dmm)",
             success_count, lang == HkLanguage::kEn ? "en" : "tc",
             inout_data->rainstorm_level,
             inout_data->thunderstorm_active ? 1 : 0, inout_data->peak_rain_mm);
    return true;
}
