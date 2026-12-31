#ifndef HK_DASHBOARD_UI_H_
#define HK_DASHBOARD_UI_H_

#include <cstdint>
#include <string>

#include "hk_canvas.h"
#include "hk_map_data.h"
#include "hk_weather_model.h"

struct HkFontPack {
    ZFontView f12;    // 12px Hong Kong TC (compact labels, map, sidebar, footer)
    ZFontView f14;    // 14px Hong Kong TC (forecast paragraphs, tips, status)
    ZFontView f16;    // 16px Hong Kong TC Semibold (headers, titles, temps)
    ZFontView num42;  // 42px bold numerals (Page 1 hero temperature)

    bool valid() const {
        return f12.valid() && f14.valid() && f16.valid() && num42.valid();
    }
};

struct HkUiState {
    HkPage current_page = HkPage::kLocalWeather;
    // Page-specific sub-views toggled by OK click:
    // Page 2: false = 3x3 all-9-day grid, true = 9-day temperature trend + details
    bool fnd_chart_mode = false;
    // Page 3: false = Temperature (°C), true = 60-min Rainfall (mm)
    bool map_rainfall_mode = false;
    // Page 4: false = Map + Top Districts + Brief Alerts, true = Full Warning Details & 18-district rain table
    bool storm_detail_mode = false;
    // Page 5: false = Storm Track Map, true = Full TC Bulletin & Forecast Table (or Signal Scale)
    bool tc_detail_mode = false;
    // Page 6: false = 24h Tide Curve + Sun/Moon, true = All 7 Live Tide Stations + Astro Summary
    bool tide_stations_mode = false;
    // Temporary status banner message (e.g. "正在更新天文台資料...")
    std::string toast_message;
};

class HkDashboardUi {
public:
    explicit HkDashboardUi(const HkFontPack& fonts) : fonts_(fonts) {}

    // Render any of the 6 core weather, storm & astronomy dashboard pages:
    // ① 本區天氣 -> ② 九天預報 -> ③ 十八區實時地圖 -> ④ 大雨及雷暴區域資訊 -> ⑤ 風暴路徑圖 -> ⑥ 天文及潮位 -> ①
    void RenderPage(HkCanvas& c, const HkWeatherData& wx,
                    const HkDeviceStatus& dev, const HkUiState& ui) const;

    // Boot / sync splash screen
    void RenderSplash(HkCanvas& c, const char* status_line,
                      const char* sub_line,
                      HkLanguage lang = HkLanguage::kTc) const;

    // Settings menu (triggered by 1.5s OK long-press)
    void RenderSettingsMenu(HkCanvas& c, const HkDeviceStatus& dev,
                            int selected_index) const;

    // 18-district home selector with live HK map preview
    void RenderDistrictPicker(HkCanvas& c, int selected_district,
                              HkLanguage lang = HkLanguage::kTc) const;

    // SoftAP Wi-Fi provisioning portal screen with 2 QR codes
    void RenderWifiPortalScreen(HkCanvas& c, const char* ap_ssid,
                                const char* ap_ip,
                                const char* status_msg,
                                HkLanguage lang = HkLanguage::kTc) const;

    // Shutdown screen before power-latch release
    void RenderShutdownScreen(HkCanvas& c,
                              HkLanguage lang = HkLanguage::kTc) const;

private:
    void DrawHeader(HkCanvas& c, const char* title,
                    const HkDeviceStatus& dev, const std::string& wx_time,
                    const HkWeatherData* wx = nullptr) const;
    void DrawBottomNav(HkCanvas& c, HkPage active, const char* ok_hint,
                       HkLanguage lang = HkLanguage::kTc) const;
    void DrawHkCoastBase(HkCanvas& c, const HkMapViewport& vp,
                         bool shade_land) const;

    void RenderPage1Local(HkCanvas& c, const HkWeatherData& wx,
                          const HkDeviceStatus& dev) const;
    void RenderPage2NineDay(HkCanvas& c, const HkWeatherData& wx,
                            const HkDeviceStatus& dev, bool chart_mode) const;
    void RenderPage3DistrictMap(HkCanvas& c, const HkWeatherData& wx,
                                const HkDeviceStatus& dev,
                                bool rainfall_mode) const;
    void RenderPage4HeavyRainThunder(HkCanvas& c, const HkWeatherData& wx,
                                     const HkDeviceStatus& dev,
                                     bool detail_mode) const;
    void RenderPage5StormTrack(HkCanvas& c, const HkWeatherData& wx,
                               const HkDeviceStatus& dev,
                               bool detail_mode) const;
    void RenderPage6AstroTide(HkCanvas& c, const HkWeatherData& wx,
                              const HkDeviceStatus& dev,
                              bool stations_mode) const;

    HkFontPack fonts_;
};

#endif  // HK_DASHBOARD_UI_H_
