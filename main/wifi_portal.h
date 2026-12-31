#ifndef WIFI_PORTAL_H_
#define WIFI_PORTAL_H_

#include <atomic>
#include <cstdint>
#include <string>

#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "hk_weather_model.h"
#include "rtc_pcf8563.h"

struct HkAppConfig {
    std::string wifi_ssid;
    std::string wifi_password;
    uint8_t home_district = 4;        // Default: 油尖旺 / Yau Tsim Mong (HKO)
    HkLanguage language = HkLanguage::kTc;
    uint16_t refresh_interval_min = 15;
    uint16_t auto_cycle_sec = 60;
    bool alert_auto_jump = true;
};

class WifiPortalManager {
public:
    static constexpr const char* kApSsid = "ZECTRIX-HK-WX";
    static constexpr const char* kApIp = "192.168.4.1";

    WifiPortalManager();
    ~WifiPortalManager();

    esp_err_t Init();

    // Load/save persistent config in NVS (falls back to Kconfig defaults).
    void LoadConfig(HkAppConfig* out);
    esp_err_t SaveConfig(const HkAppConfig& cfg);

    // Connect to 2.4 GHz Wi-Fi in STA mode; waits up to timeout_ms for IP.
    bool ConnectSta(const std::string& ssid, const std::string& password,
                    uint32_t timeout_ms = 15000);
    void DisconnectSta();
    bool IsConnected() const;
    int GetRssi() const;
    std::string GetIpAddress() const;

    // Hong Kong time (HKT-8): seed/reload from quartz PCF8563 RTC and sync directly
    // from Hong Kong Observatory (official stdtime.gov.hk SNTP + data.weather.gov.hk Date).
    void InitTimezoneAndLoadRtc(RtcPcf8563* rtc);
    bool LoadSystemClockFromRtc(RtcPcf8563* rtc);
    bool ApplyEpochAndSaveRtc(int64_t utc_epoch, RtcPcf8563* rtc, const char* source);
    void StartSntpSync();
    bool WaitSntpAndSaveRtc(RtcPcf8563* rtc, uint32_t timeout_ms = 2000);
    void StopSntpSync();
    bool SyncSntpAndSaveRtc(RtcPcf8563* rtc, uint32_t timeout_ms = 8000);
    bool GetLocalClock(std::string* hhmm, std::string* mmdd,
                       int* year = nullptr, int* month = nullptr,
                       int* day = nullptr) const;

    // SoftAP web configuration portal (http://192.168.4.1) with Captive Portal DNS
    // and live nearby 2.4 GHz Wi-Fi network scanning.
    esp_err_t StartConfigPortal(const HkAppConfig& current_cfg);
    void StopConfigPortal();
    bool ConsumePortalSubmitted(HkAppConfig* updated_cfg);

private:
    static void WifiEventHandler(void* arg, esp_event_base_t base,
                                 int32_t id, void* data);
    static void DnsServerTask(void* arg);
    static esp_err_t HandleRootGet(httpd_req_t* req);
    static esp_err_t HandleScanGet(httpd_req_t* req);
    static esp_err_t HandleSavePost(httpd_req_t* req);
    static esp_err_t HandleCaptiveRedirect(httpd_req_t* req, httpd_err_code_t err);

    esp_netif_t* sta_netif_ = nullptr;
    esp_netif_t* ap_netif_ = nullptr;
    EventGroupHandle_t events_ = nullptr;
    httpd_handle_t httpd_ = nullptr;
    TaskHandle_t dns_task_ = nullptr;
    int dns_sock_ = -1;

    std::atomic<bool> wifi_connected_{false};
    std::atomic<bool> sta_want_connect_{false};
    std::atomic<bool> portal_submitted_{false};
    std::atomic<bool> dns_running_{false};
    int sta_retry_count_ = 0;
    std::string ip_addr_;
    HkAppConfig portal_cfg_;
    bool initialized_ = false;
    bool sntp_started_ = false;
};

#endif  // WIFI_PORTAL_H_
