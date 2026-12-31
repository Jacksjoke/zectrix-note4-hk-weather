#include "wifi_portal.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/time.h>
#include <vector>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "hk_map_data.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

namespace {

constexpr char kTag[] = "wifi_portal";
constexpr char kNvsNamespace[] = "hk_wx_cfg";
constexpr EventBits_t kBitConnected = BIT0;
constexpr EventBits_t kBitFailed = BIT1;
constexpr int kMaxStaRetries = 4;

std::string UrlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out.push_back(' ');
        } else if (in[i] == '%' && i + 2 < in.size() &&
                   std::isxdigit(static_cast<unsigned char>(in[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(in[i + 2]))) {
            char hex[3] = {in[i + 1], in[i + 2], '\0'};
            out.push_back(static_cast<char>(std::strtol(hex, nullptr, 16)));
            i += 2;
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::string HtmlEscape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string JsonEscape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool GetFormParam(const std::string& body, const char* key, std::string* val) {
    const std::string prefix = std::string(key) + "=";
    size_t pos = 0;
    while (pos < body.size()) {
        size_t amp = body.find('&', pos);
        if (amp == std::string::npos) amp = body.size();
        if (amp - pos >= prefix.size() &&
            body.compare(pos, prefix.size(), prefix) == 0) {
            *val = UrlDecode(body.substr(pos + prefix.size(), amp - pos - prefix.size()));
            return true;
        }
        pos = amp + 1;
    }
    return false;
}

void AppendDistrictOptions(std::string* html, HkRegionGroup group,
                           const char* group_label, uint8_t selected, bool en) {
    *html += "<optgroup label='";
    *html += group_label;
    *html += "'>";
    for (int i = 0; i < kHkDistrictCount; ++i) {
        const auto& m = GetHkDistrictMeta(i);
        if (m.region != group) continue;
        char opt[200];
        if (en) {
            std::snprintf(opt, sizeof(opt), "<option value='%d'%s>%s · Stn: %s</option>",
                          i, (i == selected ? " selected" : ""),
                          m.en_name, m.en_station_1);
        } else {
            std::snprintf(opt, sizeof(opt), "<option value='%d'%s>%s · 測站：%s</option>",
                          i, (i == selected ? " selected" : ""),
                          m.hko_name, m.temp_station_1);
        }
        *html += opt;
    }
    *html += "</optgroup>";
}

}  // namespace

WifiPortalManager::WifiPortalManager() = default;

WifiPortalManager::~WifiPortalManager() {
    StopConfigPortal();
    if (events_ != nullptr) {
        vEventGroupDelete(events_);
        events_ = nullptr;
    }
}

esp_err_t WifiPortalManager::Init() {
    if (initialized_) return ESP_OK;

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) return err;

    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    sta_netif_ = esp_netif_create_default_wifi_sta();
    ap_netif_ = esp_netif_create_default_wifi_ap();
    events_ = xEventGroupCreate();
    if (!events_) return ESP_ERR_NO_MEM;

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) return err;

    err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                     &WifiPortalManager::WifiEventHandler, this);
    if (err != ESP_OK) return err;
    err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                     &WifiPortalManager::WifiEventHandler, this);
    if (err != ESP_OK) return err;

    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) return err;

    initialized_ = true;
    return ESP_OK;
}

void WifiPortalManager::LoadConfig(HkAppConfig* out) {
    if (!out) return;
    out->wifi_ssid = CONFIG_HKWX_WIFI_SSID;
    out->wifi_password = CONFIG_HKWX_WIFI_PASSWORD;
    out->home_district = static_cast<uint8_t>(
        std::clamp(CONFIG_HKWX_DEFAULT_DISTRICT, 0, kHkDistrictCount - 1));
    out->refresh_interval_min = static_cast<uint16_t>(
        std::clamp(CONFIG_HKWX_REFRESH_INTERVAL_MIN, 5, 120));
    out->auto_cycle_sec = static_cast<uint16_t>(
        std::clamp(CONFIG_HKWX_AUTO_CYCLE_SEC, 0, 600));
#ifdef CONFIG_HKWX_DEFAULT_LANG_EN
    out->language = HkLanguage::kEn;
#else
    out->language = HkLanguage::kTc;
#endif
#ifdef CONFIG_HKWX_ALERT_AUTO_JUMP
    out->alert_auto_jump = true;
#else
    out->alert_auto_jump = false;
#endif

    nvs_handle_t h = 0;
    if (nvs_open(kNvsNamespace, NVS_READONLY, &h) != ESP_OK) {
        return;
    }

    auto readStr = [&](const char* key, std::string* dst) {
        size_t len = 0;
        if (nvs_get_str(h, key, nullptr, &len) == ESP_OK && len >= 1 && len <= 128) {
            std::vector<char> buf(len, '\0');
            if (nvs_get_str(h, key, buf.data(), &len) == ESP_OK) {
                dst->assign(buf.data());
            }
        }
    };

    readStr("ssid", &out->wifi_ssid);
    readStr("pass", &out->wifi_password);

    uint8_t d = out->home_district;
    if (nvs_get_u8(h, "district", &d) == ESP_OK && d < kHkDistrictCount) {
        out->home_district = d;
    }
    uint8_t lg = static_cast<uint8_t>(out->language);
    if (nvs_get_u8(h, "lang", &lg) == ESP_OK && lg <= 1) {
        out->language = (lg == 1) ? HkLanguage::kEn : HkLanguage::kTc;
    }
    uint16_t rmin = out->refresh_interval_min;
    if (nvs_get_u16(h, "ref_min", &rmin) == ESP_OK && rmin >= 5 && rmin <= 120) {
        out->refresh_interval_min = rmin;
    }
    uint8_t cfg_ver = 1;
    (void)nvs_get_u8(h, "cfg_ver", &cfg_ver);

    uint16_t cyc = out->auto_cycle_sec;
    if (nvs_get_u16(h, "cyc_sec", &cyc) == ESP_OK && cyc <= 600) {
        if (cfg_ver < 2 && cyc == 0 && CONFIG_HKWX_AUTO_CYCLE_SEC > 0) {
            // One-time upgrade migration: v1 defaulted cyc_sec=0; enable idle auto-switch by default.
            out->auto_cycle_sec = static_cast<uint16_t>(
                std::clamp(CONFIG_HKWX_AUTO_CYCLE_SEC, 0, 600));
        } else {
            out->auto_cycle_sec = cyc;
        }
    }
    uint8_t aj = out->alert_auto_jump ? 1 : 0;
    if (nvs_get_u8(h, "alert_jmp", &aj) == ESP_OK) {
        out->alert_auto_jump = (aj != 0);
    }

    nvs_close(h);
    if (cfg_ver < 2) {
        SaveConfig(*out);
    }
}

esp_err_t WifiPortalManager::SaveConfig(const HkAppConfig& cfg) {
    nvs_handle_t h = 0;
    esp_err_t err = nvs_open(kNvsNamespace, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_str(h, "ssid", cfg.wifi_ssid.c_str());
    if (err == ESP_OK) err = nvs_set_str(h, "pass", cfg.wifi_password.c_str());
    if (err == ESP_OK) err = nvs_set_u8(h, "district", cfg.home_district);
    if (err == ESP_OK) err = nvs_set_u8(h, "lang", static_cast<uint8_t>(cfg.language));
    if (err == ESP_OK) err = nvs_set_u16(h, "ref_min", cfg.refresh_interval_min);
    if (err == ESP_OK) err = nvs_set_u16(h, "cyc_sec", cfg.auto_cycle_sec);
    if (err == ESP_OK) err = nvs_set_u8(h, "alert_jmp", cfg.alert_auto_jump ? 1 : 0);
    if (err == ESP_OK) err = nvs_set_u8(h, "cfg_ver", 2);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

void WifiPortalManager::WifiEventHandler(void* arg, esp_event_base_t base,
                                         int32_t id, void* data) {
    auto* self = static_cast<WifiPortalManager*>(arg);
    if (!self) return;

    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        self->sta_retry_count_ = 0;
        if (self->sta_want_connect_.load()) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const auto* disc = static_cast<const wifi_event_sta_disconnected_t*>(data);
        const int reason = disc ? static_cast<int>(disc->reason) : -1;
        self->wifi_connected_.store(false);
        self->ip_addr_.clear();
        if (self->sta_want_connect_.load() && self->sta_retry_count_ < kMaxStaRetries) {
            ++self->sta_retry_count_;
            ESP_LOGW(kTag, "STA disconnected (reason=%d), retry %d/%d",
                     reason, self->sta_retry_count_, kMaxStaRetries);
            esp_wifi_connect();
        } else if (self->sta_want_connect_.load()) {
            ESP_LOGW(kTag, "STA connect failed after %d retries (reason=%d)",
                     kMaxStaRetries, reason);
            self->sta_want_connect_.store(false);
            xEventGroupSetBits(self->events_, kBitFailed);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto* ev = static_cast<ip_event_got_ip_t*>(data);
        char ip[32];
        std::snprintf(ip, sizeof(ip), IPSTR, IP2STR(&ev->ip_info.ip));
        self->ip_addr_ = ip;
        self->wifi_connected_.store(true);
        self->sta_retry_count_ = 0;
        ESP_LOGI(kTag, "STA connected, IP=%s", ip);
        xEventGroupSetBits(self->events_, kBitConnected);
    }
}

bool WifiPortalManager::ConnectSta(const std::string& ssid,
                                   const std::string& password,
                                   uint32_t timeout_ms) {
    if (!initialized_ || ssid.empty()) return false;

    StopConfigPortal();
    sta_want_connect_.store(false);
    esp_wifi_stop();
    xEventGroupClearBits(events_, kBitConnected | kBitFailed);
    wifi_connected_.store(false);
    ip_addr_.clear();
    sta_want_connect_.store(true);

    wifi_config_t wcfg = {};
    std::strncpy(reinterpret_cast<char*>(wcfg.sta.ssid), ssid.c_str(),
                 sizeof(wcfg.sta.ssid) - 1);
    std::strncpy(reinterpret_cast<char*>(wcfg.sta.password), password.c_str(),
                 sizeof(wcfg.sta.password) - 1);
    wcfg.sta.threshold.authmode =
        password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    wcfg.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wcfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    wcfg.sta.pmf_cfg.capable = true;
    wcfg.sta.pmf_cfg.required = false;

    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA, &wcfg) != ESP_OK ||
        esp_wifi_start() != ESP_OK) {
        sta_want_connect_.store(false);
        return false;
    }

    const EventBits_t bits = xEventGroupWaitBits(
        events_, kBitConnected | kBitFailed, pdTRUE, pdFALSE,
        pdMS_TO_TICKS(timeout_ms));
    const bool ok = (bits & kBitConnected) != 0;
    if (ok) {
        // Enable Wi-Fi modem sleep only after association succeeds
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    } else {
        sta_want_connect_.store(false);
    }
    return ok;
}

void WifiPortalManager::DisconnectSta() {
    StopSntpSync();
    sta_want_connect_.store(false);
    wifi_connected_.store(false);
    ip_addr_.clear();
    esp_wifi_stop();
}

bool WifiPortalManager::IsConnected() const {
    return wifi_connected_.load();
}

int WifiPortalManager::GetRssi() const {
    if (!wifi_connected_.load()) return -100;
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        return ap.rssi;
    }
    return -70;
}

std::string WifiPortalManager::GetIpAddress() const {
    return ip_addr_;
}

void WifiPortalManager::InitTimezoneAndLoadRtc(RtcPcf8563* rtc) {
    // Hong Kong Time: UTC+8 (POSIX TZ sign is inverted: HKT-8)
    setenv("TZ", "HKT-8", 1);
    tzset();
    LoadSystemClockFromRtc(rtc);
}

bool WifiPortalManager::LoadSystemClockFromRtc(RtcPcf8563* rtc) {
    if (rtc == nullptr) return false;
    std::tm local_tm = {};
    if (!rtc->GetTime(local_tm)) {
        return false;
    }
    const int year = local_tm.tm_year + 1900;
    if (year < 2024 || year > 2099 ||
        local_tm.tm_mon < 0 || local_tm.tm_mon > 11 ||
        local_tm.tm_mday < 1 || local_tm.tm_mday > 31 ||
        local_tm.tm_hour < 0 || local_tm.tm_hour > 23 ||
        local_tm.tm_min < 0 || local_tm.tm_min > 59 ||
        local_tm.tm_sec < 0 || local_tm.tm_sec > 59) {
        ESP_LOGW(kTag, "Ignoring out-of-range PCF8563 RTC time");
        return false;
    }
    local_tm.tm_isdst = 0;
    const std::time_t epoch = std::mktime(&local_tm);
    if (epoch <= 1700000000 || epoch >= 2500000000) {
        return false;
    }
    timeval tv = {.tv_sec = epoch, .tv_usec = 0};
    settimeofday(&tv, nullptr);
    ESP_LOGD(kTag, "Loaded system clock from PCF8563 RTC: %04d-%02d-%02d %02d:%02d:%02d",
             year, local_tm.tm_mon + 1, local_tm.tm_mday,
             local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
    return true;
}

bool WifiPortalManager::ApplyEpochAndSaveRtc(int64_t utc_epoch, RtcPcf8563* rtc,
                                             const char* source) {
    if (utc_epoch <= 1700000000LL || utc_epoch >= 2500000000LL) {
        return false;
    }
    const std::time_t epoch = static_cast<std::time_t>(utc_epoch);
    timeval tv = {.tv_sec = epoch, .tv_usec = 0};
    settimeofday(&tv, nullptr);

    std::tm local_tm = {};
    localtime_r(&epoch, &local_tm);
    if (local_tm.tm_year + 1900 < 2024) {
        return false;
    }
    if (rtc != nullptr) {
        if (!rtc->SetTime(local_tm)) {
            ESP_LOGW(kTag, "Failed to write %s time to PCF8563 RTC",
                     source ? source : "network");
        }
    }
    ESP_LOGI(kTag, "Clock synced from %s (HKT): %04d-%02d-%02d %02d:%02d:%02d",
             source ? source : "network",
             local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday,
             local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
    return true;
}

void WifiPortalManager::StartSntpSync() {
    if (!wifi_connected_.load()) return;
    if (sntp_started_) {
        esp_sntp_stop();
        sntp_started_ = false;
    }
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    // Server 0: Hong Kong Observatory's official Hong Kong Time (HKT) atomic NTP server
    esp_sntp_setservername(0, "stdtime.gov.hk");
    esp_sntp_setservername(1, "pool.ntp.org");
    esp_sntp_init();
    sntp_started_ = true;
}

bool WifiPortalManager::WaitSntpAndSaveRtc(RtcPcf8563* rtc, uint32_t timeout_ms) {
    if (!sntp_started_ || !wifi_connected_.load()) return false;

    const TickType_t start = xTaskGetTickCount();
    const TickType_t limit = pdMS_TO_TICKS(timeout_ms);
    while (true) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            const std::time_t now = std::time(nullptr);
            std::tm local_tm = {};
            localtime_r(&now, &local_tm);
            if (local_tm.tm_year + 1900 >= 2024) {
                if (rtc != nullptr) {
                    rtc->SetTime(local_tm);
                }
                ESP_LOGI(kTag, "HKO SNTP synced (stdtime.gov.hk, HKT): %04d-%02d-%02d %02d:%02d:%02d",
                         local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday,
                         local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
                return true;
            }
        }
        if (timeout_ms == 0 || (xTaskGetTickCount() - start) >= limit) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    ESP_LOGW(kTag, "HKO SNTP did not finish within %u ms (will fall back to HKO HTTPS Date)",
             static_cast<unsigned>(timeout_ms));
    return false;
}

void WifiPortalManager::StopSntpSync() {
    if (sntp_started_) {
        esp_sntp_stop();
        sntp_started_ = false;
    }
}

bool WifiPortalManager::SyncSntpAndSaveRtc(RtcPcf8563* rtc, uint32_t timeout_ms) {
    if (!wifi_connected_.load()) return false;
    StartSntpSync();
    const bool ok = WaitSntpAndSaveRtc(rtc, timeout_ms);
    StopSntpSync();
    return ok;
}

bool WifiPortalManager::GetLocalClock(std::string* hhmm, std::string* mmdd,
                                      int* year, int* month, int* day) const {
    const std::time_t now = std::time(nullptr);
    std::tm local_tm = {};
    localtime_r(&now, &local_tm);
    if (local_tm.tm_year + 1900 < 2024) {
        return false;
    }
    if (hhmm) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02d:%02d", local_tm.tm_hour, local_tm.tm_min);
        *hhmm = buf;
    }
    if (mmdd) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02d/%02d", local_tm.tm_mon + 1, local_tm.tm_mday);
        *mmdd = buf;
    }
    if (year) *year = local_tm.tm_year + 1900;
    if (month) *month = local_tm.tm_mon + 1;
    if (day) *day = local_tm.tm_mday;
    return true;
}

void WifiPortalManager::DnsServerTask(void* arg) {
    auto* self = static_cast<WifiPortalManager*>(arg);
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGW(kTag, "Captive DNS socket open failed");
        self->dns_task_ = nullptr;
        vTaskDelete(nullptr);
        return;
    }
    self->dns_sock_ = sock;

    timeval tv = {.tv_sec = 0, .tv_usec = 250000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ESP_LOGW(kTag, "Captive DNS bind port 53 failed");
        close(sock);
        self->dns_sock_ = -1;
        self->dns_task_ = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    uint8_t buf[256];
    while (self->dns_running_.load(std::memory_order_acquire)) {
        sockaddr_in client = {};
        socklen_t clen = sizeof(client);
        const int n = recvfrom(sock, buf, sizeof(buf) - 16, 0,
                               reinterpret_cast<sockaddr*>(&client), &clen);
        if (n < 12) continue;

        // Locate end of single DNS question: labels ending with 0x00 + QTYPE(2) + QCLASS(2)
        int qend = 12;
        while (qend < n && buf[qend] != 0) {
            qend += buf[qend] + 1;
        }
        qend += 5;  // null label + QTYPE + QCLASS
        if (qend > n || qend + 16 > static_cast<int>(sizeof(buf))) continue;

        // Turn query into standard response resolving all domains to 192.168.4.1
        buf[2] = 0x81;  // QR=1, RD=1
        buf[3] = 0x80;  // RA=1, RCODE=0 (No error)
        buf[4] = 0x00;
        buf[5] = 0x01;  // QDCOUNT=1
        buf[6] = 0x00;
        buf[7] = 0x01;  // ANCOUNT=1
        buf[8] = 0x00;
        buf[9] = 0x00;  // NSCOUNT=0
        buf[10] = 0x00;
        buf[11] = 0x00; // ARCOUNT=0

        // Append Answer RR: pointer to offset 12 (0xC00C), Type A, Class IN, TTL 60, 192.168.4.1
        static constexpr uint8_t kAnswer[16] = {
            0xC0, 0x0C,
            0x00, 0x01,  // TYPE A
            0x00, 0x01,  // CLASS IN
            0x00, 0x00, 0x00, 0x3C,  // TTL 60s
            0x00, 0x04,              // RDLENGTH 4
            192, 168, 4, 1,
        };
        std::memcpy(buf + qend, kAnswer, sizeof(kAnswer));
        sendto(sock, buf, qend + sizeof(kAnswer), 0,
               reinterpret_cast<sockaddr*>(&client), clen);
    }

    close(sock);
    self->dns_sock_ = -1;
    self->dns_task_ = nullptr;
    vTaskDelete(nullptr);
}

esp_err_t WifiPortalManager::StartConfigPortal(const HkAppConfig& current_cfg) {
    StopConfigPortal();
    portal_cfg_ = current_cfg;
    portal_submitted_.store(false, std::memory_order_release);
    sta_want_connect_.store(false);
    wifi_connected_.store(false);
    ip_addr_.clear();

    esp_wifi_stop();

    wifi_config_t ap_cfg = {};
    std::strncpy(reinterpret_cast<char*>(ap_cfg.ap.ssid), kApSsid,
                 sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len = static_cast<uint8_t>(std::strlen(kApSsid));
    ap_cfg.ap.channel = 6;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;

    // Use AP+STA mode so the web portal can scan nearby 2.4 GHz Wi-Fi networks live.
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err != ESP_OK) return err;

    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.stack_size = 8192;
    hcfg.max_uri_handlers = 8;
    hcfg.lru_purge_enable = true;
    err = httpd_start(&httpd_, &hcfg);
    if (err != ESP_OK) return err;

    const httpd_uri_t root_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = &WifiPortalManager::HandleRootGet,
        .user_ctx = this,
    };
    const httpd_uri_t scan_uri = {
        .uri = "/scan",
        .method = HTTP_GET,
        .handler = &WifiPortalManager::HandleScanGet,
        .user_ctx = this,
    };
    const httpd_uri_t save_uri = {
        .uri = "/save",
        .method = HTTP_POST,
        .handler = &WifiPortalManager::HandleSavePost,
        .user_ctx = this,
    };
    httpd_register_uri_handler(httpd_, &root_uri);
    httpd_register_uri_handler(httpd_, &scan_uri);
    httpd_register_uri_handler(httpd_, &save_uri);
    // Redirect Apple/Android/Windows captive-portal probes straight to http://192.168.4.1/
    httpd_register_err_handler(httpd_, HTTPD_404_NOT_FOUND,
                               &WifiPortalManager::HandleCaptiveRedirect);

    // Start lightweight Captive Portal DNS responder (UDP 53 -> 192.168.4.1)
    dns_running_.store(true, std::memory_order_release);
    xTaskCreate(&WifiPortalManager::DnsServerTask, "captive_dns", 4096,
                this, 3, &dns_task_);

    ESP_LOGI(kTag, "SoftAP captive portal running: SSID=%s http://%s", kApSsid, kApIp);
    return ESP_OK;
}

void WifiPortalManager::StopConfigPortal() {
    dns_running_.store(false, std::memory_order_release);
    if (dns_task_ != nullptr) {
        for (int i = 0; i < 20 && dns_task_ != nullptr; ++i) {
            vTaskDelay(pdMS_TO_TICKS(25));
        }
    }
    if (httpd_ != nullptr) {
        httpd_stop(httpd_);
        httpd_ = nullptr;
    }
}

bool WifiPortalManager::ConsumePortalSubmitted(HkAppConfig* updated_cfg) {
    if (!portal_submitted_.exchange(false, std::memory_order_acquire)) return false;
    if (updated_cfg) *updated_cfg = portal_cfg_;
    return true;
}

esp_err_t WifiPortalManager::HandleCaptiveRedirect(httpd_req_t* req,
                                                   httpd_err_code_t /*err*/) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, "Redirecting to setup...", HTTPD_RESP_USE_STRLEN);
}

esp_err_t WifiPortalManager::HandleScanGet(httpd_req_t* req) {
    wifi_scan_config_t sc = {};
    sc.show_hidden = false;
    sc.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    sc.scan_time.active.min = 80;
    sc.scan_time.active.max = 220;

    std::string json = "{\"aps\":[";
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t count = 20;
        std::vector<wifi_ap_record_t> recs(count);
        if (esp_wifi_scan_get_ap_records(&count, recs.data()) == ESP_OK) {
            recs.resize(count);
            std::sort(recs.begin(), recs.end(),
                      [](const wifi_ap_record_t& a, const wifi_ap_record_t& b) {
                          return a.rssi > b.rssi;
                      });
            std::vector<std::string> seen;
            bool first = true;
            for (const auto& ap : recs) {
                std::string s(reinterpret_cast<const char*>(ap.ssid));
                if (s.empty() || s == kApSsid) continue;
                if (std::find(seen.begin(), seen.end(), s) != seen.end()) continue;
                seen.push_back(s);
                if (!first) json += ",";
                first = false;
                char item[160];
                std::snprintf(item, sizeof(item),
                              "{\"ssid\":\"%s\",\"rssi\":%d,\"open\":%s}",
                              JsonEscape(s).c_str(), static_cast<int>(ap.rssi),
                              ap.authmode == WIFI_AUTH_OPEN ? "true" : "false");
                json += item;
                if (seen.size() >= 12) break;
            }
        }
    }
    json += "]}";

    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json.c_str(), json.size());
}

esp_err_t WifiPortalManager::HandleRootGet(httpd_req_t* req) {
    auto* self = static_cast<WifiPortalManager*>(req->user_ctx);

    // Optional query string ?lang=en or ?lang=tc toggles portal display language immediately
    bool en = (self->portal_cfg_.language == HkLanguage::kEn);
    char qbuf[48] = {};
    if (httpd_req_get_url_query_str(req, qbuf, sizeof(qbuf)) == ESP_OK) {
        char lval[12] = {};
        if (httpd_query_key_value(qbuf, "lang", lval, sizeof(lval)) == ESP_OK) {
            if (std::strcmp(lval, "en") == 0) en = true;
            else if (std::strcmp(lval, "tc") == 0) en = false;
        }
    }

    std::string html;
    html.reserve(10500);
    html += "<!DOCTYPE html><html lang='";
    html += en ? "en" : "zh-HK";
    html += "'><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1,maximum-scale=1'>"
            "<title>";
    html += en ? "ZECTRIX NOTE 4 HK Weather Setup" : "ZECTRIX NOTE 4 香港天氣快速設定";
    html +=
        "</title>"
        "<style>"
        "*{box-sizing:border-box}"
        "body{font-family:-apple-system,BlinkMacSystemFont,'PingFang HK',sans-serif;"
        "background:#f3f5f8;color:#111827;margin:0;padding:16px 12px 32px}"
        ".wrap{max-width:440px;margin:0 auto}"
        ".hero{background:#111827;color:#fff;border-radius:14px;padding:16px 18px;margin-bottom:14px}"
        ".htop{display:flex;justify-content:space-between;align-items:flex-start;gap:8px}"
        ".hero h1{font-size:17px;margin:0 0 4px}"
        ".hero p{font-size:12px;color:#cbd5e1;margin:0}"
        ".langbar{display:flex;gap:4px;flex-shrink:0}"
        ".lbtn{padding:4px 8px;border-radius:7px;font-size:11px;font-weight:700;text-decoration:none;"
        "border:1px solid #475569;color:#e2e8f0;background:#1f2937}"
        ".lbtn.on{background:#fff;color:#111827;border-color:#fff}"
        ".steps{display:flex;gap:6px;margin-top:10px;font-size:11px}"
        ".step{flex:1;text-align:center;background:#1f2937;padding:5px 4px;border-radius:8px;color:#e5e7eb}"
        ".card{background:#fff;border:1px solid #e2e8f0;border-radius:14px;padding:16px;margin-bottom:12px;"
        "box-shadow:0 1px 3px rgba(0,0,0,.04)}"
        ".ctitle{font-size:14px;font-weight:700;margin:0 0 10px;display:flex;justify-content:space-between;align-items:center}"
        ".scanbtn{background:#f1f5f9;color:#0f172a;border:1px solid #cbd5e1;border-radius:8px;"
        "padding:5px 10px;font-size:12px;font-weight:600;cursor:pointer}"
        ".aps{display:flex;flex-direction:column;gap:6px;margin-bottom:12px;max-height:190px;overflow-y:auto}"
        ".ap{display:flex;justify-content:space-between;align-items:center;padding:9px 11px;"
        "border:1px solid #e2e8f0;border-radius:10px;background:#f8fafc;cursor:pointer;font-size:14px}"
        ".ap:active,.ap.sel{border-color:#111827;background:#eef2ff}"
        ".ap-meta{font-size:12px;color:#64748b;white-space:nowrap;margin-left:8px}"
        "label{display:block;margin-top:11px;font-size:13px;font-weight:600;color:#334155}"
        "input,select{width:100%;padding:11px 12px;margin-top:5px;border:1px solid #cbd5e1;"
        "border-radius:10px;font-size:16px;background:#fff;color:#0f172a}"
        "input:focus,select:focus{outline:none;border-color:#111827}"
        ".pw-row{display:flex;gap:6px;align-items:center;margin-top:5px}"
        ".pw-row input{margin-top:0;flex:1}"
        ".eye{padding:11px 12px;border:1px solid #cbd5e1;border-radius:10px;background:#f8fafc;"
        "font-size:13px;font-weight:600;color:#334155;cursor:pointer;white-space:nowrap}"
        ".hint{font-size:12px;color:#64748b;margin-top:5px;line-height:1.4}"
        ".submit{margin-top:6px;width:100%;padding:14px;background:#111827;color:#fff;border:none;"
        "border-radius:12px;font-size:16px;font-weight:700;cursor:pointer}"
        ".submit:disabled{opacity:.6}"
        "</style></head><body><div class='wrap'>"
        "<div class='hero'><div class='htop'><div><h1>";
    html += en ? "ZECTRIX NOTE 4 HK Weather Setup" : "ZECTRIX NOTE 4 香港天氣設定";
    html += "</h1><p>";
    html += en ? "① Local → ② 9-Day → ③ 18-Dist Live Map → ④ Storm → ⑤ TC Track → ⑥ Astro & Tide"
               : "① 本區 → ② 九天 → ③ 十八區實時地圖 → ④ 大雨雷暴 → ⑤ 風暴路徑圖 → ⑥ 天文潮位";
    html += "</p></div><div class='langbar'>"
            "<a class='lbtn";
    html += en ? "" : " on";
    html += "' href='/?lang=tc'>繁體中文</a><a class='lbtn";
    html += en ? " on" : "";
    html += "' href='/?lang=en'>EN</a></div></div><div class='steps'><div class='step'>";
    html += en ? "1. Pick Wi-Fi" : "1. 點選 Wi-Fi";
    html += "</div><div class='step'>";
    html += en ? "2. District & Lang" : "2. 分區及語言";
    html += "</div><div class='step'>";
    html += en ? "3. Save & Sync" : "3. 儲存自動同步";
    html += "</div></div></div>"
            "<form id='cfgForm' method='POST' action='/save'>"
            "<div class='card'><div class='ctitle'><span>";
    html += en ? "① Connect to 2.4 GHz Wi-Fi" : "① 連接 2.4 GHz Wi-Fi";
    html += "</span><button type='button' class='scanbtn' id='scanBtn' onclick='scanWifi()'>";
    html += en ? "Scan Wi-Fi" : "掃描附近 Wi-Fi";
    html += "</button></div><div id='apList' class='aps'><div class='hint'>";
    html += en ? "Scanning nearby 2.4 GHz Wi-Fi networks..." : "正在掃描附近 2.4 GHz Wi-Fi 熱點...";
    html += "</div></div><label for='ssid'>";
    html += en ? "Wi-Fi Name (SSID)" : "Wi-Fi 名稱 (SSID)";
    html += "</label><input id='ssid' name='ssid' required autocomplete='off' placeholder='";
    html += en ? "Tap a network above or type SSID" : "點選上方熱點或手動輸入";
    html += "' value='" + HtmlEscape(self->portal_cfg_.wifi_ssid) + "'>"
            "<label for='pass'>";
    html += en ? "Wi-Fi Password" : "Wi-Fi 密碼";
    html += "</label><div class='pw-row'><input id='pass' name='pass' type='password' autocomplete='off' placeholder='";
    html += en ? "Leave blank for open network" : "開放式熱點可留空";
    html += "' value='" + HtmlEscape(self->portal_cfg_.wifi_password) + "'>"
            "<button type='button' class='eye' onclick='togglePw(this)'>";
    html += en ? "Show" : "顯示";
    html += "</button></div><div class='hint'>";
    html += en ? "Note: ESP32-S3 supports 2.4 GHz Wi-Fi networks only."
               : "提示：ESP32-S3 僅支援 2.4 GHz Wi-Fi 頻段。";
    html += "</div></div><div class='card'><div class='ctitle'><span>";
    html += en ? "② HKO Weather & Display Settings" : "② 香港天文台及顯示設定";
    html += "</span></div><label for='lang'>";
    html += en ? "Display & HKO API Language / 顯示語言" : "顯示及天文台語言 / Language";
    html += "</label><select id='lang' name='lang'>";
    html += en ? "<option value='tc'>繁體中文 (Traditional Chinese · lang=tc)</option>"
                 "<option value='en' selected>English (lang=en)</option>"
               : "<option value='tc' selected>繁體中文 (Traditional Chinese · lang=tc)</option>"
                 "<option value='en'>English (lang=en)</option>";
    html += "</select><label for='district'>";
    html += en ? "Home District (Page ① Local Weather)" : "本區分區（① 本區天氣預設地點）";
    html += "</label><select id='district' name='district'>";

    AppendDistrictOptions(&html, HkRegionGroup::kHongKongIsland,
                          en ? "Hong Kong Island (4)" : "香港島 (4區)",
                          self->portal_cfg_.home_district, en);
    AppendDistrictOptions(&html, HkRegionGroup::kKowloon,
                          en ? "Kowloon (5)" : "九龍 (5區)",
                          self->portal_cfg_.home_district, en);
    AppendDistrictOptions(&html, HkRegionGroup::kNewTerritories,
                          en ? "New Territories (8)" : "新界 (8區)",
                          self->portal_cfg_.home_district, en);
    AppendDistrictOptions(&html, HkRegionGroup::kIslands,
                          en ? "Islands (1)" : "離島 (1區)",
                          self->portal_cfg_.home_district, en);

    html += "</select><label for='ref_min'>";
    html += en ? "Auto-Refresh Interval (Auto 5 min on HKO Alert)"
               : "自動更新間隔（天文台發警報時自動加速至 5 分鐘）";
    html += "</label><select id='ref_min' name='ref_min'>";
    static constexpr uint16_t kRefPresets[4] = {10, 15, 30, 60};
    bool matched_ref = false;
    for (uint16_t r : kRefPresets) {
        char opt[96];
        const bool sel = (self->portal_cfg_.refresh_interval_min == r);
        if (sel) matched_ref = true;
        if (en) {
            std::snprintf(opt, sizeof(opt), "<option value='%u'%s>Every %u min%s</option>",
                          static_cast<unsigned>(r), sel ? " selected" : "",
                          static_cast<unsigned>(r), r == 15 ? " (Recommended)" : "");
        } else {
            std::snprintf(opt, sizeof(opt), "<option value='%u'%s>每 %u 分鐘%s</option>",
                          static_cast<unsigned>(r), sel ? " selected" : "",
                          static_cast<unsigned>(r), r == 15 ? "（建議）" : "");
        }
        html += opt;
    }
    if (!matched_ref) {
        char opt[96];
        std::snprintf(opt, sizeof(opt),
                      en ? "<option value='%u' selected>Every %u min</option>"
                         : "<option value='%u' selected>每 %u 分鐘</option>",
                      static_cast<unsigned>(self->portal_cfg_.refresh_interval_min),
                      static_cast<unsigned>(self->portal_cfg_.refresh_interval_min));
        html += opt;
    }

    html += "</select><label for='cyc_sec'>";
    html += en ? "Idle Auto-Switch 6 Pages (When No Manual Control)"
               : "無人操作自動輪播六頁（①→②→③→④→⑤→⑥）";
    html += "</label><select id='cyc_sec' name='cyc_sec'>";
    static constexpr uint16_t kCycPresets[5] = {30, 60, 120, 300, 0};
    bool matched_cyc = false;
    for (uint16_t cs : kCycPresets) {
        char opt[120];
        const bool sel = (self->portal_cfg_.auto_cycle_sec == cs);
        if (sel) matched_cyc = true;
        if (cs == 0) {
            std::snprintf(opt, sizeof(opt),
                          en ? "<option value='0'%s>Off (Manual button press only)</option>"
                             : "<option value='0'%s>關閉（僅手動按鍵翻頁）</option>",
                          sel ? " selected" : "");
        } else if (cs == 60) {
            std::snprintf(opt, sizeof(opt),
                          en ? "<option value='60'%s>Every 60 seconds (Recommended)</option>"
                             : "<option value='60'%s>每 60 秒自動切換（建議）</option>",
                          sel ? " selected" : "");
        } else if (cs >= 120 && (cs % 60) == 0) {
            std::snprintf(opt, sizeof(opt),
                          en ? "<option value='%u'%s>Every %u minutes</option>"
                             : "<option value='%u'%s>每 %u 分鐘自動切換</option>",
                          static_cast<unsigned>(cs), sel ? " selected" : "",
                          static_cast<unsigned>(cs / 60));
        } else {
            std::snprintf(opt, sizeof(opt),
                          en ? "<option value='%u'%s>Every %u seconds</option>"
                             : "<option value='%u'%s>每 %u 秒自動切換</option>",
                          static_cast<unsigned>(cs), sel ? " selected" : "",
                          static_cast<unsigned>(cs));
        }
        html += opt;
    }
    if (!matched_cyc) {
        char opt[96];
        std::snprintf(opt, sizeof(opt),
                      en ? "<option value='%u' selected>Every %u seconds</option>"
                         : "<option value='%u' selected>每 %u 秒</option>",
                      static_cast<unsigned>(self->portal_cfg_.auto_cycle_sec),
                      static_cast<unsigned>(self->portal_cfg_.auto_cycle_sec));
        html += opt;
    }

    html += "</select><label for='alert_jmp'>";
    html += en ? "Auto-Jump Page on Severe HKO Warning (Typhoon / Rainstorm)"
               : "天文台嚴重警報自動跳轉（暴雨 / 風球 / 雷暴）";
    html += "</label><select id='alert_jmp' name='alert_jmp'>";
    if (en) {
        html += self->portal_cfg_.alert_auto_jump
                    ? "<option value='1' selected>Enabled (LED pulse + auto-jump to alert page)</option>"
                      "<option value='0'>Disabled (Header warning badge only)</option>"
                    : "<option value='1'>Enabled (LED pulse + auto-jump to alert page)</option>"
                      "<option value='0' selected>Disabled (Header warning badge only)</option>";
    } else {
        html += self->portal_cfg_.alert_auto_jump
                    ? "<option value='1' selected>開啟（建議：綠燈提示 + 自動切至警報頁）</option>"
                      "<option value='0'>關閉（僅顯示頁頂警告標誌）</option>"
                    : "<option value='1'>開啟（建議：綠燈提示 + 自動切至警報頁）</option>"
                      "<option value='0' selected>關閉（僅顯示頁頂警告標誌）</option>";
    }
    html += "</select></div><button id='saveBtn' class='submit' type='submit'>";
    html += en ? "Save Settings & Connect" : "儲存設定並連線";
    html += "</button></form></div><script>var EN=";
    html += en ? "true" : "false";
    html +=
        ";"
        "function togglePw(b){var p=document.getElementById('pass');"
        "p.type=(p.type==='password')?'text':'password';"
        "b.textContent=(p.type==='password')?(EN?'Show':'顯示'):(EN?'Hide':'隱藏');}"
        "function sigBars(r){return r>=-55?'▂▄▆█':(r>=-68?'▂▄▆░':(r>=-78?'▂▄░░':'▂░░░'));}"
        "function pickAp(ssid,open){"
        "document.getElementById('ssid').value=ssid;"
        "var pw=document.getElementById('pass');if(open){pw.value='';}else{pw.focus();}"
        "document.querySelectorAll('.ap').forEach(function(e){e.classList.toggle('sel',e.dataset.ssid===ssid);});}"
        "function scanWifi(){"
        "var btn=document.getElementById('scanBtn'),box=document.getElementById('apList');"
        "btn.disabled=true;btn.textContent=EN?'Scanning...':'掃描中...';"
        "fetch('/scan').then(function(r){return r.json();}).then(function(d){"
        "box.innerHTML='';"
        "if(!d.aps||!d.aps.length){box.innerHTML=\"<div class='hint'>\"+(EN?'No 2.4 GHz networks found. Please type SSID manually.':'未找到 2.4 GHz 熱點，請手動輸入名稱。')+\"</div>\";return;}"
        "d.aps.forEach(function(ap){"
        "var el=document.createElement('div');el.className='ap';el.dataset.ssid=ap.ssid;"
        "var s=document.createElement('span');s.textContent=ap.ssid;"
        "var m=document.createElement('span');m.className='ap-meta';"
        "m.textContent=(ap.open?(EN?'Open ':'開放 '):(EN?'Secured ':'加密 '))+sigBars(ap.rssi);"
        "el.appendChild(s);el.appendChild(m);"
        "el.onclick=function(){pickAp(ap.ssid,ap.open);};box.appendChild(el);});"
        "}).catch(function(){box.innerHTML=\"<div class='hint'>\"+(EN?'Scan unavailable. Please enter Wi-Fi SSID below.':'無法掃描，請直接輸入 Wi-Fi 名稱。')+\"</div>\";})"
        ".finally(function(){btn.disabled=false;btn.textContent=EN?'Rescan':'重新掃描';});}"
        "document.getElementById('cfgForm').onsubmit=function(){"
        "var b=document.getElementById('saveBtn');b.disabled=true;"
        "b.textContent=EN?'Saving & connecting...':'正在儲存並連線...';};"
        "setTimeout(scanWifi,200);"
        "</script></body></html>";

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, html.c_str(), html.size());
}

esp_err_t WifiPortalManager::HandleSavePost(httpd_req_t* req) {
    auto* self = static_cast<WifiPortalManager*>(req->user_ctx);
    const int total = std::min<int>(req->content_len, 1024);
    std::string body(static_cast<size_t>(total), '\0');
    int received = 0;
    while (received < total) {
        const int r = httpd_req_recv(req, body.data() + received, total - received);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            return ESP_FAIL;
        }
        received += r;
    }
    body.resize(static_cast<size_t>(received));

    std::string val;
    if (GetFormParam(body, "ssid", &val)) self->portal_cfg_.wifi_ssid = val;
    if (GetFormParam(body, "pass", &val)) self->portal_cfg_.wifi_password = val;
    if (GetFormParam(body, "lang", &val)) {
        self->portal_cfg_.language = (val == "en" || val == "1") ? HkLanguage::kEn : HkLanguage::kTc;
    }
    if (GetFormParam(body, "district", &val)) {
        const int d = std::atoi(val.c_str());
        self->portal_cfg_.home_district = static_cast<uint8_t>(std::clamp(d, 0, kHkDistrictCount - 1));
    }
    if (GetFormParam(body, "ref_min", &val)) {
        const int r = std::atoi(val.c_str());
        self->portal_cfg_.refresh_interval_min = static_cast<uint16_t>(std::clamp(r, 5, 120));
    }
    if (GetFormParam(body, "cyc_sec", &val)) {
        const int c = std::atoi(val.c_str());
        self->portal_cfg_.auto_cycle_sec = static_cast<uint16_t>(std::clamp(c, 0, 600));
    }
    if (GetFormParam(body, "alert_jmp", &val)) {
        self->portal_cfg_.alert_auto_jump = (val != "0");
    }

    self->SaveConfig(self->portal_cfg_);

    const bool en = (self->portal_cfg_.language == HkLanguage::kEn);
    const auto& dm = GetHkDistrictMeta(self->portal_cfg_.home_district);
    std::string resp;
    resp.reserve(1280);
    resp += "<!DOCTYPE html><html lang='";
    resp += en ? "en" : "zh-HK";
    resp += "'><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'><title>";
    resp += en ? "Settings Saved" : "設定已儲存";
    resp +=
        "</title>"
        "<style>body{font-family:-apple-system,'PingFang HK',sans-serif;background:#f3f5f8;"
        "color:#111827;margin:0;padding:36px 16px;text-align:center}"
        ".card{max-width:400px;margin:0 auto;background:#fff;border-radius:16px;padding:24px 20px;"
        "border:1px solid #e2e8f0;box-shadow:0 2px 8px rgba(0,0,0,.05)}"
        ".ok{width:52px;height:52px;line-height:52px;border-radius:50%;background:#111827;color:#fff;"
        "font-size:26px;margin:0 auto 12px}"
        ".sum{text-align:left;background:#f8fafc;border-radius:10px;padding:12px 14px;margin:14px 0;font-size:14px}"
        ".sum div{margin:4px 0}p{font-size:13px;color:#475569;line-height:1.5}</style></head><body>"
        "<div class='card'><div class='ok'>✓</div><h2>";
    resp += en ? "Settings Saved!" : "設定已儲存！";
    resp += "</h2><div class='sum'><div><b>Wi-Fi: </b>" + HtmlEscape(self->portal_cfg_.wifi_ssid) + "</div>";
    resp += std::string("<div><b>") + (en ? "Language: " : "顯示語言：") + "</b>" +
            (en ? "English" : "繁體中文") + "</div>";
    if (en) {
        resp += "<div><b>Home District: </b>" + std::string(dm.en_name) + " (" +
                std::string(dm.en_station_1) + ")</div></div>"
                "<p>ZECTRIX NOTE 4 is connecting to your Wi-Fi and syncing live Hong Kong Observatory data. You may close this window now.</p>";
    } else {
        resp += "<div><b>本區分區：</b>" + std::string(dm.hko_name) + "（" +
                std::string(dm.temp_station_1) + "）</div></div>"
                "<p>ZECTRIX NOTE 4 正在自動連接您的 Wi-Fi 並下載香港天文台即時天氣資料，現在可以關閉此視窗。</p>";
    }
    resp += "</div></body></html>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Connection", "close");
    const esp_err_t send_err = httpd_resp_send(req, resp.c_str(), resp.size());
    // Signal main loop AFTER sending the confirmation response to avoid tearing down SoftAP mid-reply
    self->portal_submitted_.store(true, std::memory_order_release);
    return send_err;
}
