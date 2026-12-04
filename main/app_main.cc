#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hk_canvas.h"
#include "hk_dashboard_ui.h"
#include "hk_weather_model.h"
#include "hko_client.h"
#include "sdkconfig.h"
#include "wifi_portal.h"
#include "zectrix_board.h"
#include "zectrix_epd.h"

extern "C" {
extern const uint8_t kFont12Start[] asm("_binary_font_hk_12_zfont_start");
extern const uint8_t kFont12End[]   asm("_binary_font_hk_12_zfont_end");
extern const uint8_t kFont14Start[] asm("_binary_font_hk_14_zfont_start");
extern const uint8_t kFont14End[]   asm("_binary_font_hk_14_zfont_end");
extern const uint8_t kFont16Start[] asm("_binary_font_hk_16_zfont_start");
extern const uint8_t kFont16End[]   asm("_binary_font_hk_16_zfont_end");
extern const uint8_t kFont42Start[] asm("_binary_font_num_42_zfont_start");
extern const uint8_t kFont42End[]   asm("_binary_font_num_42_zfont_end");
}

namespace {

constexpr char kTag[] = "hk_weather_app";
constexpr int kMaxPartialBeforeFull = 6;

class HkWeatherApp {
public:
    HkWeatherApp() = default;

    void Run() {
        // 1. Initialize ZECTRIX NOTE 4 hardware (asserts GPIO17 battery latch first!)
        esp_err_t err = board_.Init();
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "Board init failed: %s", esp_err_to_name(err));
        }

        // 2. Initialize SSD2683 4.2" 400x300 e-paper display driver
        zectrix_epd_config_t epd_cfg = {};
        zectrix_epd_get_default_config(&epd_cfg);
        err = zectrix_epd_new(&epd_cfg, &epd_);
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "EPD init failed: %s", esp_err_to_name(err));
            return;
        }

        // 3. Load embedded Hong Kong Traditional Chinese bitmap fonts
        if (!LoadEmbeddedFonts()) {
            ESP_LOGE(kTag, "Failed to load embedded .zfont assets");
            return;
        }
        HkDashboardUi ui(fonts_);

        // 4. Initialize NVS, Wi-Fi stack, timezone (HKT-8), and seed clock from PCF8563 RTC
        ESP_ERROR_CHECK(wifi_.Init());
        wifi_.LoadConfig(&cfg_);
        wifi_.InitTimezoneAndLoadRtc(board_.rtc());

        // 5. Boot splash screen
        const bool en = (cfg_.language == HkLanguage::kEn);
        ui.RenderSplash(canvas_,
                        en ? "Starting HK Weather Dashboard..." : "正在啟動香港天氣儀表板…",
                        "ZECTRIX NOTE 4 · 4.2\" E-Paper", cfg_.language);
        FlushFull();

        // 6. Connect Wi-Fi or launch SoftAP provisioning portal if unconfigured
        if (cfg_.wifi_ssid.empty()) {
            RunWifiPortal(ui, en ? "First-time setup: scan Left QR to join AP & open setup"
                                 : "首次使用：請掃描左側 QR 碼加入熱點自動開啟設定頁");
        } else {
            ConnectAndInitialSync(ui);
        }

        // 7. Main 4-page circular dashboard event loop:
        //    ① 本區天氣 -> ② 九天預報 -> ③ 十八區溫度 -> ④ 大雨及雷暴區域資訊 -> ①
        HkUiState ui_state;
        ui_state.current_page = HkPage::kLocalWeather;
        ApplyWarningAlertTransition(&ui_state, true);
        RenderAndFlushDashboard(ui, ui_state, true);

        int64_t last_cycle_us = esp_timer_get_time();

        while (true) {
            ZectrixButtonEvent ev = {};
            const bool got_btn = board_.WaitButton(&ev, pdMS_TO_TICKS(1000));
            const int64_t now_us = esp_timer_get_time();

            if (got_btn) {
                last_cycle_us = now_us;

                // Global 3-second DOWN hold -> clean hardware shutdown (GPIO17 release)
                if (ev.button == ZectrixButton::kDown &&
                    ev.action == ZectrixButtonAction::kLongPress) {
                    Shutdown(ui);
                }

                // 1.5-second OK hold -> Settings Menu (District / Refresh / Cycle / Alert / Wi-Fi)
                if (ev.button == ZectrixButton::kOk &&
                    ev.action == ZectrixButtonAction::kLongPress) {
                    const bool need_sync = RunSettingsMenu(ui);
                    if (need_sync) {
                        SyncWeatherWithFeedback(ui, &ui_state);
                    }
                    RenderAndFlushDashboard(ui, ui_state, true);
                    last_cycle_us = esp_timer_get_time();
                    continue;
                }

                if (ev.action == ZectrixButtonAction::kClick) {
                    if (ev.button == ZectrixButton::kDown) {
                        // Advance circularly: ① -> ② -> ③ -> ④ -> ①
                        ui_state.current_page = NextHkPage(ui_state.current_page);
                        RenderAndFlushDashboard(ui, ui_state, true);
                    } else if (ev.button == ZectrixButton::kUp) {
                        // Reverse circularly: ① -> ④ -> ③ -> ② -> ①
                        ui_state.current_page = PrevHkPage(ui_state.current_page);
                        RenderAndFlushDashboard(ui, ui_state, true);
                    } else if (ev.button == ZectrixButton::kOk) {
                        HandlePageOkAction(ui, &ui_state);
                    }
                }
                continue;
            }

            // Storm-adaptive HKO auto-refresh:
            // Automatically accelerates to CONFIG_HKWX_STORM_REFRESH_MIN (default 5 min)
            // whenever a severe HKO warning signal is in force.
            const uint16_t effective_min =
                wx_.severe_warning_active
                    ? std::min<uint16_t>(cfg_.refresh_interval_min,
                                         static_cast<uint16_t>(CONFIG_HKWX_STORM_REFRESH_MIN))
                    : cfg_.refresh_interval_min;
            const int64_t refresh_period_us =
                static_cast<int64_t>(effective_min) * 60LL * 1000000LL;
            if (now_us - last_sync_us_ >= refresh_period_us) {
                ESP_LOGI(kTag, "Auto-refresh interval reached (%u min, storm=%d)",
                         static_cast<unsigned>(effective_min),
                         wx_.severe_warning_active ? 1 : 0);
                SyncWeatherWithFeedback(ui, &ui_state);
                RenderAndFlushDashboard(ui, ui_state, true);
                last_cycle_us = esp_timer_get_time();
                continue;
            }

            // Optional page auto-cycle: ① -> ② -> ③ -> ④ -> ①
            if (cfg_.auto_cycle_sec > 0) {
                const int64_t cycle_us =
                    static_cast<int64_t>(cfg_.auto_cycle_sec) * 1000000LL;
                if (now_us - last_cycle_us >= cycle_us) {
                    ui_state.current_page = NextHkPage(ui_state.current_page);
                    RenderAndFlushDashboard(ui, ui_state, true);
                    last_cycle_us = esp_timer_get_time();
                }
            }
        }
    }

private:
    bool LoadEmbeddedFonts() {
        return HkCanvas::LoadFont(kFont12Start, static_cast<size_t>(kFont12End - kFont12Start),
                                  &fonts_.f12) &&
               HkCanvas::LoadFont(kFont14Start, static_cast<size_t>(kFont14End - kFont14Start),
                                  &fonts_.f14) &&
               HkCanvas::LoadFont(kFont16Start, static_cast<size_t>(kFont16End - kFont16Start),
                                  &fonts_.f16) &&
               HkCanvas::LoadFont(kFont42Start, static_cast<size_t>(kFont42End - kFont42Start),
                                  &fonts_.num42);
    }

    HkDeviceStatus BuildDeviceStatus() {
        HkDeviceStatus dev;
        dev.wifi_connected = wifi_.IsConnected();
        dev.wifi_rssi = wifi_.GetRssi();
        dev.wifi_ssid = cfg_.wifi_ssid;
        dev.ip_address = wifi_.GetIpAddress();
        dev.time_valid = wifi_.GetLocalClock(&dev.clock_hhmm, &dev.date_label);

        const ZectrixPowerSnapshot pwr = board_.ReadPowerSnapshot();
        dev.battery_valid = pwr.battery_valid;
        dev.battery_percent = pwr.battery_percent;
        dev.battery_mv = pwr.battery_mv;
        dev.charging = pwr.charge.charging;

        dev.home_district = cfg_.home_district;
        dev.language = cfg_.language;
        dev.refresh_interval_min = cfg_.refresh_interval_min;
        dev.auto_cycle_sec = cfg_.auto_cycle_sec;
        dev.alert_auto_jump = cfg_.alert_auto_jump;
        dev.storm_fast_poll_active = wx_.severe_warning_active;
        return dev;
    }

    void PulseAlertLed(int pulses) {
        for (int i = 0; i < pulses; ++i) {
            board_.SetPowerLed(true);
            vTaskDelay(pdMS_TO_TICKS(180));
            board_.SetPowerLed(false);
            vTaskDelay(pdMS_TO_TICKS(180));
        }
    }

    void ApplyWarningAlertTransition(HkUiState* state, bool initial_boot) {
        if (!state) return;
        const bool changed = (wx_.warning_signature != last_warning_sig_);
        const bool has_new_severe =
            wx_.severe_warning_active && !wx_.warning_signature.empty() && changed;

        if (has_new_severe) {
            ESP_LOGW(kTag, "HKO severe warning active/changed: %s",
                     wx_.warning_signature.c_str());
            if (!initial_boot) {
                PulseAlertLed(3);
            }
            if (cfg_.alert_auto_jump) {
                if (wx_.typhoon_signal > 0) {
                    // Showcase official HKO Typhoon signal emblem & TC bulletin on Page 1
                    state->current_page = HkPage::kLocalWeather;
                } else if (wx_.rainstorm_level > 0 || wx_.thunderstorm_active ||
                           wx_.nt_flood_active || wx_.local_heavy_rain_active) {
                    // Jump straight to Page 4 regional heavy rain & thunderstorm info
                    state->current_page = HkPage::kHeavyRainThunder;
                    state->storm_detail_mode = false;
                }
            }
        }
        last_warning_sig_ = wx_.warning_signature;
    }

    void FlushFull() {
        if (!epd_) return;
        esp_err_t err = zectrix_epd_power_on(epd_);
        if (err == ESP_OK) {
            err = zectrix_epd_refresh_full_1bpp(epd_, canvas_.data(), canvas_.size());
        }
        zectrix_epd_power_off(epd_);
        if (err == ESP_OK) {
            has_full_base_ = true;
            partial_count_ = 0;
        } else {
            ESP_LOGW(kTag, "EPD full refresh failed: %s", esp_err_to_name(err));
            has_full_base_ = false;
        }
    }

    void FlushPartialRect(int x, int y, int w, int h) {
        if (!epd_) return;
        if (!has_full_base_ || partial_count_ >= kMaxPartialBeforeFull) {
            FlushFull();
            return;
        }
        const int aligned_x = x & ~7;
        const int aligned_w = std::min(HkCanvas::kWidth - aligned_x, ((x + w + 7) & ~7) - aligned_x);
        const zectrix_epd_rect_t rect = {aligned_x, y, aligned_w, h};
        const auto patch = canvas_.ExtractPatch(rect.x, rect.y, rect.width, rect.height);

        esp_err_t err = zectrix_epd_power_on(epd_);
        if (err == ESP_OK) {
            err = zectrix_epd_refresh_partial_1bpp(epd_, &rect, patch.data(), patch.size());
        }
        zectrix_epd_power_off(epd_);
        if (err == ESP_OK) {
            ++partial_count_;
        } else {
            ESP_LOGW(kTag, "EPD partial refresh fallback to full: %s", esp_err_to_name(err));
            FlushFull();
        }
    }

    void RenderAndFlushDashboard(const HkDashboardUi& ui, const HkUiState& state,
                                 bool full_refresh) {
        const HkDeviceStatus dev = BuildDeviceStatus();
        ui.RenderPage(canvas_, wx_, dev, state);
        if (full_refresh) {
            FlushFull();
        } else {
            FlushPartialRect(0, 24, HkCanvas::kWidth, 258);
        }
        board_.DrainButtons();
    }

    void ConnectAndInitialSync(const HkDashboardUi& ui) {
        const bool en = (cfg_.language == HkLanguage::kEn);
        std::string msg = (en ? "Connecting Wi-Fi: " : "正在連線 Wi-Fi：") + cfg_.wifi_ssid;
        ui.RenderSplash(canvas_, msg.c_str(),
                        en ? "Will sync live Hong Kong Observatory data once connected"
                           : "連接後將自動向香港天文台同步實時天氣",
                        cfg_.language);
        FlushFull();

        board_.SetPowerLed(true);
        const bool connected = wifi_.ConnectSta(cfg_.wifi_ssid, cfg_.wifi_password, 15000);
        if (connected) {
            ui.RenderSplash(canvas_,
                            en ? "Wi-Fi connected, syncing time & HKO feeds..."
                               : "Wi-Fi 已連線，正在同步時間及天文台資料…",
                            wifi_.GetIpAddress().c_str(), cfg_.language);
            FlushFull();
            wifi_.SyncSntpAndSaveRtc(board_.rtc(), 6000);
            hko_.FetchAll(&wx_, cfg_.language);
            last_sync_us_ = esp_timer_get_time();
        } else {
            wx_.last_error = en ? "Wi-Fi failed — hold OK to open QR Setup"
                                : "Wi-Fi 連線失敗，長按 OK 可開啟網頁配網";
            last_sync_us_ = esp_timer_get_time();
        }
        board_.SetPowerLed(false);
    }

    void SyncWeatherWithFeedback(const HkDashboardUi& ui, HkUiState* state) {
        const bool en = (cfg_.language == HkLanguage::kEn);
        board_.SetPowerLed(true);
        HkUiState busy_state = *state;
        busy_state.toast_message = en ? "Syncing HKO weather data..." : "正在更新香港天文台資料…";
        const HkDeviceStatus dev = BuildDeviceStatus();
        ui.RenderPage(canvas_, wx_, dev, busy_state);
        FlushPartialRect(40, 256, 320, 24);

        if (!wifi_.IsConnected() && !cfg_.wifi_ssid.empty()) {
            wifi_.ConnectSta(cfg_.wifi_ssid, cfg_.wifi_password, 12000);
        }
        if (wifi_.IsConnected()) {
            wifi_.SyncSntpAndSaveRtc(board_.rtc(), 4000);
            hko_.FetchAll(&wx_, cfg_.language);
        } else {
            wx_.last_error = en ? "Wi-Fi disconnected — hold OK for Settings"
                                : "Wi-Fi 未連線，請長按 OK 檢查設定";
        }
        last_sync_us_ = esp_timer_get_time();
        board_.SetPowerLed(false);
        ApplyWarningAlertTransition(state, false);
    }

    void HandlePageOkAction(const HkDashboardUi& ui, HkUiState* state) {
        switch (state->current_page) {
            case HkPage::kLocalWeather:
                SyncWeatherWithFeedback(ui, state);
                RenderAndFlushDashboard(ui, *state, true);
                break;
            case HkPage::kNineDayForecast:
                state->fnd_chart_mode = !state->fnd_chart_mode;
                RenderAndFlushDashboard(ui, *state, true);
                break;
            case HkPage::kDistrictMap:
                state->map_rainfall_mode = !state->map_rainfall_mode;
                RenderAndFlushDashboard(ui, *state, true);
                break;
            case HkPage::kHeavyRainThunder:
                state->storm_detail_mode = !state->storm_detail_mode;
                RenderAndFlushDashboard(ui, *state, true);
                break;
            default:
                break;
        }
    }

    bool RunSettingsMenu(const HkDashboardUi& ui) {
        constexpr int kMenuCount = 7;
        int sel = 0;
        bool need_sync = false;
        auto draw = [&](bool full) {
            ui.RenderSettingsMenu(canvas_, BuildDeviceStatus(), sel);
            if (full) FlushFull();
            else FlushPartialRect(12, 28, 376, 216);
        };
        draw(true);

        while (true) {
            ZectrixButtonEvent ev = {};
            if (!board_.WaitButton(&ev, portMAX_DELAY)) continue;

            if (ev.button == ZectrixButton::kDown &&
                ev.action == ZectrixButtonAction::kLongPress) {
                Shutdown(ui);
            }
            if (ev.button == ZectrixButton::kOk &&
                ev.action == ZectrixButtonAction::kLongPress) {
                return need_sync;
            }
            if (ev.action != ZectrixButtonAction::kClick) continue;

            if (ev.button == ZectrixButton::kUp) {
                sel = (sel + kMenuCount - 1) % kMenuCount;
                draw(false);
            } else if (ev.button == ZectrixButton::kDown) {
                sel = (sel + 1) % kMenuCount;
                draw(false);
            } else if (ev.button == ZectrixButton::kOk) {
                if (sel == 0) {
                    RunDistrictPicker(ui);
                    draw(true);
                } else if (sel == 1) {
                    // Toggle Traditional Chinese <-> English and refresh HKO feeds on exit
                    cfg_.language = (cfg_.language == HkLanguage::kTc)
                                        ? HkLanguage::kEn
                                        : HkLanguage::kTc;
                    wifi_.SaveConfig(cfg_);
                    need_sync = true;
                    draw(true);
                } else if (sel == 2) {
                    // Cycle refresh interval: 5 -> 10 -> 15 -> 30 -> 60 min
                    static constexpr uint16_t kIntervals[] = {5, 10, 15, 30, 60};
                    size_t idx = 2;
                    for (size_t i = 0; i < 5; ++i) {
                        if (cfg_.refresh_interval_min == kIntervals[i]) {
                            idx = (i + 1) % 5;
                            break;
                        }
                    }
                    cfg_.refresh_interval_min = kIntervals[idx];
                    wifi_.SaveConfig(cfg_);
                    draw(false);
                } else if (sel == 3) {
                    // Cycle auto-rotate: Off -> 30s -> 60s -> 120s
                    static constexpr uint16_t kCycles[] = {0, 30, 60, 120};
                    size_t idx = 0;
                    for (size_t i = 0; i < 4; ++i) {
                        if (cfg_.auto_cycle_sec == kCycles[i]) {
                            idx = (i + 1) % 4;
                            break;
                        }
                    }
                    cfg_.auto_cycle_sec = kCycles[idx];
                    wifi_.SaveConfig(cfg_);
                    draw(false);
                } else if (sel == 4) {
                    cfg_.alert_auto_jump = !cfg_.alert_auto_jump;
                    wifi_.SaveConfig(cfg_);
                    draw(false);
                } else if (sel == 5) {
                    return true;  // Trigger immediate HKO sync
                } else if (sel == 6) {
                    const bool en = (cfg_.language == HkLanguage::kEn);
                    RunWifiPortal(ui, en ? "Scan Left QR to join AP · Waiting for setup..."
                                         : "掃碼加入熱點後會自動彈出設定網頁 · 等待設定中…");
                    need_sync = true;
                    return need_sync;
                }
            }
        }
    }

    void RunDistrictPicker(const HkDashboardUi& ui) {
        int sel = cfg_.home_district;
        auto draw = [&](bool full) {
            ui.RenderDistrictPicker(canvas_, sel, cfg_.language);
            if (full) FlushFull();
            else FlushPartialRect(8, 28, 384, 248);
        };
        draw(true);

        while (true) {
            ZectrixButtonEvent ev = {};
            if (!board_.WaitButton(&ev, portMAX_DELAY)) continue;
            if (ev.button == ZectrixButton::kDown &&
                ev.action == ZectrixButtonAction::kLongPress) {
                Shutdown(ui);
            }
            if (ev.button == ZectrixButton::kOk &&
                ev.action == ZectrixButtonAction::kLongPress) {
                return;
            }
            if (ev.action != ZectrixButtonAction::kClick) continue;

            if (ev.button == ZectrixButton::kUp) {
                sel = (sel + kHkDistrictCount - 1) % kHkDistrictCount;
                draw(false);
            } else if (ev.button == ZectrixButton::kDown) {
                sel = (sel + 1) % kHkDistrictCount;
                draw(false);
            } else if (ev.button == ZectrixButton::kOk) {
                cfg_.home_district = static_cast<uint8_t>(sel);
                wifi_.SaveConfig(cfg_);
                return;
            }
        }
    }

    void RunWifiPortal(const HkDashboardUi& ui, const char* initial_msg) {
        wifi_.StartConfigPortal(cfg_);
        ui.RenderWifiPortalScreen(canvas_, WifiPortalManager::kApSsid,
                                  WifiPortalManager::kApIp, initial_msg, cfg_.language);
        FlushFull();

        while (true) {
            HkAppConfig updated;
            if (wifi_.ConsumePortalSubmitted(&updated)) {
                cfg_ = updated;
                wifi_.StopConfigPortal();
                ConnectAndInitialSync(ui);
                return;
            }

            ZectrixButtonEvent ev = {};
            if (board_.WaitButton(&ev, pdMS_TO_TICKS(250))) {
                if (ev.button == ZectrixButton::kDown &&
                    ev.action == ZectrixButtonAction::kLongPress) {
                    wifi_.StopConfigPortal();
                    Shutdown(ui);
                }
                if (ev.button == ZectrixButton::kOk) {
                    wifi_.StopConfigPortal();
                    if (!cfg_.wifi_ssid.empty()) {
                        ConnectAndInitialSync(ui);
                    }
                    return;
                }
            }
        }
    }

    [[noreturn]] void Shutdown(const HkDashboardUi& ui) {
        ESP_LOGI(kTag, "Shutting down ZECTRIX NOTE 4 safely");
        wifi_.StopConfigPortal();
        wifi_.DisconnectSta();

        ui.RenderShutdownScreen(canvas_, cfg_.language);
        FlushFull();

        board_.SetPowerLed(false);
        board_.SetPeripheralPower(false);
        vTaskDelay(pdMS_TO_TICKS(100));
        // Release GPIO17 battery power latch per Zectrix Wiki
        board_.CutBatteryPower();
        vTaskDelay(pdMS_TO_TICKS(100));
        // Fallback when USB Type-C keeps the 5V rail alive
        esp_deep_sleep_start();
    }

    ZectrixBoard board_;
    zectrix_epd_handle_t epd_ = nullptr;
    WifiPortalManager wifi_;
    HkoClient hko_;
    HkFontPack fonts_;
    HkCanvas canvas_;
    HkAppConfig cfg_;
    HkWeatherData wx_;
    std::string last_warning_sig_;
    int64_t last_sync_us_ = 0;
    bool has_full_base_ = false;
    int partial_count_ = 0;
};

}  // namespace

extern "C" void app_main(void) {
    static HkWeatherApp app;
    app.Run();
}
