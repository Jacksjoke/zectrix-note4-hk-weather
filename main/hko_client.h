#ifndef HKO_CLIENT_H_
#define HKO_CLIENT_H_

#include <cstdint>
#include <string>

#include "esp_http_client.h"
#include "hk_weather_model.h"

class HkoClient {
public:
    // Fetch all HKO Open Data feeds (rhrread, flw, fnd, warnsum, warningInfo,
    // swt, live 5-min tide CSV, daily cached SRS/MRS/HLT/HHOT, plus optional
    // Tropical Cyclone Track XML from www.weather.gov.hk) over Keep-Alive HTTPS
    // with TLS certificate verification.
    // Preserves previously cached fields if a secondary endpoint fails.
    // If out_server_epoch_utc is non-null, writes the latest exact UTC epoch
    // parsed from data.weather.gov.hk's HTTP Date response header (0 if unavailable).
    bool FetchAll(HkWeatherData* inout_data, HkLanguage lang = HkLanguage::kTc,
                  int home_district = 4,
                  bool check_tc_track = true,
                  int64_t* out_server_epoch_utc = nullptr);

private:
    bool HttpGet(esp_http_client_handle_t* client_ptr, const char* url,
                 std::string* out_body, int64_t* out_date_epoch_utc = nullptr,
                 int timeout_ms = 10000);
};

#endif  // HKO_CLIENT_H_
