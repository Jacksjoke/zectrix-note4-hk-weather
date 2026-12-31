#ifndef HK_ICONS_H_
#define HK_ICONS_H_

#include "hk_canvas.h"
#include "hk_weather_model.h"

namespace hk_icons {

// Human-readable Traditional Chinese or English short label for HKO icon codes (50-93).
const char* HkoIconLabel(int code, HkLanguage lang = HkLanguage::kTc);

// Draw crisp monochrome HKO weather icon (codes 50-93) inside square [x, y, size, size].
// Tuned for both large hero size (56px) and compact 9-day card size (26px).
void DrawWeatherIcon(HkCanvas& c, int x, int y, int size, int hko_code);

// Header & status UI icons (black=false draws white on inverted black header).
void DrawWifiIcon(HkCanvas& c, int x, int y, bool connected, int rssi, bool black);
void DrawBatteryIcon(HkCanvas& c, int x, int y, int percent, bool charging,
                     bool valid, bool black);
void DrawLightningBolt(HkCanvas& c, int cx, int cy, int size, bool black = true);
void DrawRaindrop(HkCanvas& c, int cx, int cy, int r, bool filled, bool black = true);
void DrawWarningTriangle(HkCanvas& c, int cx, int cy, int size, bool black = true);

// Cartographic & meteorological UI graphic helpers
void DrawCompassRose(HkCanvas& c, int cx, int cy);
void DrawScaleBar(HkCanvas& c, int x, int y, int px_len);
// kind: 0 = humidity droplet, 1 = rainfall streaks, 2 = UV sun
void DrawMetricIcon(HkCanvas& c, int x, int y, int kind, bool black = true);
// level: 1 (低) .. 4 (高), draws 4 ascending bars inside 13x9 px
void DrawPsrBars(HkCanvas& c, int x, int y, int level, bool black = true);
// kind: 0 = rainstorm, 1 = thunder, 2 = flood, 3 = heavy rain drops (11x11 px)
void DrawMiniAlertIcon(HkCanvas& c, int x, int y, int kind, bool black = true);
// Settings menu row icon (14x14 px): 0=pin, 1=clock, 2=cycle, 3=alert, 4=sync, 5=qr, 6=globe
void DrawSettingsIcon(HkCanvas& c, int x, int y, int kind, bool black = true);
// Minimalist shield-check icon (12x13 px) for calm/all-clear status banners
void DrawShieldCheck(HkCanvas& c, int x, int y, bool black = true);
// Minimalist standby power icon (26x26 px) + Hong Kong skyline silhouette art
void DrawPowerIcon(HkCanvas& c, int cx, int cy, int r, bool black = true);
void DrawHkSkyline(HkCanvas& c, int x, int y, int w, int h, bool black = true);
// Sunrise (rising=true) or Sunset (rising=false) horizon emblem inside 22x18 px
void DrawSunHorizonIcon(HkCanvas& c, int x, int y, bool rising, bool black = true);
// Live solar/lunar position marker along the 24-hour trajectory curve
void DrawSolarMarker(HkCanvas& c, int cx, int cy, bool daytime);
// Northern-hemisphere monochrome lunar phase disc (phase_01: 0=New, 0.25=1st Qtr, 0.5=Full, 0.75=Last Qtr)
void DrawMoonPhaseIcon(HkCanvas& c, int cx, int cy, int r, float phase_01);
// Northern-hemisphere tropical cyclone spiral marker with crisp white halo
void DrawCycloneMarker(HkCanvas& c, int cx, int cy, int r);
// Compact haloed star/diamond location marker for Hong Kong on regional storm map
void DrawHkStarMarker(HkCanvas& c, int cx, int cy);

// Draw official Hong Kong Observatory monochrome warning signal emblem
// inside square [x, y, size, size] (ideal at 22-26px):
// TC1, TC3, TC8NE, TC8SE, TC8NW, TC8SW, TC9, TC10,
// WRAINA, WRAINR, WRAINB, WTS, WMSGNL, WFNTSA, WL,
// WFIREY, WFIRER, WHOT, WCOLD, WFROST, WTMW.
void DrawHkoWarningIcon(HkCanvas& c, int x, int y, int size,
                        const char* key, const char* code);

}  // namespace hk_icons

#endif  // HK_ICONS_H_
