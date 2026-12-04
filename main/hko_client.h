#ifndef HKO_CLIENT_H_
#define HKO_CLIENT_H_

#include <string>

#include "hk_weather_model.h"

class HkoClient {
public:
    // Fetch all 6 HKO Open Data JSON feeds (rhrread, flw, fnd, warnsum,
    // warningInfo, swt) over HTTPS with TLS certificate verification in
    // either Traditional Chinese (lang=tc) or English (lang=en).
    // Preserves previously cached fields if a secondary endpoint fails.
    bool FetchAll(HkWeatherData* inout_data, HkLanguage lang = HkLanguage::kTc);

private:
    bool HttpGet(const char* url, std::string* out_body, int timeout_ms = 12000);
};

#endif  // HKO_CLIENT_H_
