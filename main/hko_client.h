#ifndef HKO_CLIENT_H_
#define HKO_CLIENT_H_

#include <string>

#include "esp_http_client.h"
#include "hk_weather_model.h"

class HkoClient {
public:
    // Fetch all HKO Open Data JSON feeds (rhrread, flw, fnd, warnsum,
    // warningInfo, swt, plus daily SRS) over a reused Keep-Alive HTTPS
    // session with TLS certificate verification.
    // Preserves previously cached fields if a secondary endpoint fails.
    bool FetchAll(HkWeatherData* inout_data, HkLanguage lang = HkLanguage::kTc);

private:
    bool HttpGet(esp_http_client_handle_t* client_ptr, const char* url,
                 std::string* out_body, int timeout_ms = 10000);
};

#endif  // HKO_CLIENT_H_
