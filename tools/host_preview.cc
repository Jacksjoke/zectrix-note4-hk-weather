// Host C++17 unit test & 400x300 monochrome EPD visual simulator.
// Compiles the exact same hk_weather_ui C++ sources used on ESP32-S3 with
// -fno-exceptions -fno-rtti and renders PNG previews for visual verification.

#include <zlib.h>

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hk_canvas.h"
#include "hk_dashboard_ui.h"
#include "hk_icons.h"
#include "hk_map_data.h"
#include "hk_weather_model.h"
#include "hk_weather_parser.h"

namespace {

std::vector<uint8_t> ReadBinaryFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        std::fprintf(stderr, "Failed to open binary file: %s\n", path.c_str());
        std::exit(1);
    }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(ifs)),
                                std::istreambuf_iterator<char>());
}

std::string ReadTextFile(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) {
        std::fprintf(stderr, "Failed to open text file: %s\n", path.c_str());
        std::exit(1);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void WriteBe32(std::vector<uint8_t>* out, uint32_t v) {
    out->push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out->push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out->push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out->push_back(static_cast<uint8_t>(v & 0xFF));
}

void AppendPngChunk(std::vector<uint8_t>* png, const char type[4],
                    const uint8_t* data, size_t len) {
    WriteBe32(png, static_cast<uint32_t>(len));
    const size_t crc_start = png->size();
    png->insert(png->end(), type, type + 4);
    if (len > 0) png->insert(png->end(), data, data + len);
    const uLong crc = crc32(0L, png->data() + crc_start, static_cast<uInt>(len + 4));
    WriteBe32(png, static_cast<uint32_t>(crc));
}

void SaveCanvasPng(const HkCanvas& canvas, const std::string& path) {
    // Convert 1bpp EPD buffer (1=white, 0=black) to 8-bit grayscale PNG
    // with subtle e-paper tone (#F4F3EE paper, #141414 ink) or crisp B/W.
    constexpr int W = HkCanvas::kWidth;
    constexpr int H = HkCanvas::kHeight;
    std::vector<uint8_t> raw(static_cast<size_t>(H * (1 + W)));
    for (int y = 0; y < H; ++y) {
        raw[static_cast<size_t>(y) * (1 + W)] = 0;  // filter None
        for (int x = 0; x < W; ++x) {
            raw[static_cast<size_t>(y) * (1 + W) + 1 + x] =
                canvas.IsBlack(x, y) ? 20 : 244;
        }
    }

    uLong comp_len = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> comp(comp_len);
    const int zres = compress2(comp.data(), &comp_len, raw.data(),
                               static_cast<uLong>(raw.size()), Z_BEST_SPEED);
    assert(zres == Z_OK);
    comp.resize(comp_len);

    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    uint8_t ihdr[13] = {};
    ihdr[0] = (W >> 24) & 0xFF;
    ihdr[1] = (W >> 16) & 0xFF;
    ihdr[2] = (W >> 8) & 0xFF;
    ihdr[3] = W & 0xFF;
    ihdr[4] = (H >> 24) & 0xFF;
    ihdr[5] = (H >> 16) & 0xFF;
    ihdr[6] = (H >> 8) & 0xFF;
    ihdr[7] = H & 0xFF;
    ihdr[8] = 8;  // bit depth
    ihdr[9] = 0;  // grayscale
    AppendPngChunk(&png, "IHDR", ihdr, sizeof(ihdr));
    AppendPngChunk(&png, "IDAT", comp.data(), comp.size());
    AppendPngChunk(&png, "IEND", nullptr, 0);

    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(png.data()),
              static_cast<std::streamsize>(png.size()));
    std::printf("Saved %s\n", path.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "Usage: %s <assets_dir> <hko_json_dir> <out_dir>\n", argv[0]);
        return 1;
    }
    const std::string assets_dir = argv[1];
    const std::string json_dir = argv[2];
    const std::string out_dir = argv[3];

    auto b12 = ReadBinaryFile(assets_dir + "/font_hk_12.zfont");
    auto b14 = ReadBinaryFile(assets_dir + "/font_hk_14.zfont");
    auto b16 = ReadBinaryFile(assets_dir + "/font_hk_16.zfont");
    auto b42 = ReadBinaryFile(assets_dir + "/font_num_42.zfont");

    HkFontPack fonts;
    assert(HkCanvas::LoadFont(b12.data(), b12.size(), &fonts.f12));
    assert(HkCanvas::LoadFont(b14.data(), b14.size(), &fonts.f14));
    assert(HkCanvas::LoadFont(b16.data(), b16.size(), &fonts.f16));
    assert(HkCanvas::LoadFont(b42.data(), b42.size(), &fonts.num42));
    assert(fonts.valid());

    // 1. Parse LIVE HKO JSON files and assert key parsed values!
    HkWeatherData live;
    assert(hk_weather::ParseRhrreadJson(ReadTextFile(json_dir + "/hko_rhrread.json"), &live));
    assert(hk_weather::ParseFlwJson(ReadTextFile(json_dir + "/hko_flw.json"), &live));
    assert(hk_weather::ParseFndJson(ReadTextFile(json_dir + "/hko_fnd.json"), &live));
    assert(hk_weather::ParseWarnsumJson(ReadTextFile(json_dir + "/hko_warnsum.json"), &live));
    assert(hk_weather::ParseWarningInfoJson(ReadTextFile(json_dir + "/hko_warningInfo.json"), &live));
    assert(hk_weather::ParseSwtJson(ReadTextFile(json_dir + "/hko_swt.json"), &live));
    hk_weather::FinalizeWeatherData(&live);

    assert(live.has_rhrread && live.has_flw && live.has_fnd);
    assert(live.humidity_valid && live.humidity_percent > 0);
    for (int i = 0; i < kHkDistrictCount; ++i) {
        assert(live.districts[i].temp_valid);
        assert(live.districts[i].rain_valid);
    }
    for (int i = 0; i < kHkForecastDays; ++i) {
        assert(live.forecast[i].valid);
        assert(!live.forecast[i].date_short.empty());
    }
    std::printf("LIVE HKO JSON assertions PASSED! (HKO temp=%dC, RH=%d%%, day0=%s %d-%dC)\n",
                live.districts[4].temp_c, live.humidity_percent,
                live.forecast[0].date_short.c_str(),
                live.forecast[0].min_temp, live.forecast[0].max_temp);

    // Test circular page order: ① -> ② -> ③ -> ④ -> ⑤ -> ⑥ -> ①
    HkPage p = HkPage::kLocalWeather;
    p = NextHkPage(p); assert(p == HkPage::kNineDayForecast);
    p = NextHkPage(p); assert(p == HkPage::kDistrictMap);
    p = NextHkPage(p); assert(p == HkPage::kHeavyRainThunder);
    p = NextHkPage(p); assert(p == HkPage::kStormTrack);
    p = NextHkPage(p); assert(p == HkPage::kAstroTide);
    p = NextHkPage(p); assert(p == HkPage::kLocalWeather);
    p = PrevHkPage(p); assert(p == HkPage::kAstroTide);
    p = PrevHkPage(p); assert(p == HkPage::kStormTrack);

    // Test HKO Open Data SRS JSON parsing & NOAA Hong Kong astronomical fallback
    const std::string srs_today_json = R"({
      "fields": ["YYYY-MM-DD", "RISE", "TRAN.", "SET"],
      "data": [["2026-12-05", "06:49", "12:14", "17:39"]]
    })";
    const std::string srs_tom_json = R"({
      "fields": ["YYYY-MM-DD", "RISE", "TRAN.", "SET"],
      "data": [["2026-12-06", "06:50", "12:15", "17:39"]]
    })";
    assert(hk_weather::ParseSrsJson(srs_today_json, &live.sun_today));
    assert(hk_weather::ParseSrsJson(srs_tom_json, &live.sun_tomorrow));
    hk_weather::FinalizeWeatherData(&live);
    assert(live.sun_today.valid && live.sun_today.from_hko_api);
    assert(live.sun_today.sunrise_hhmm == "06:49");
    assert(live.sun_today.transit_hhmm == "12:14");
    assert(live.sun_today.sunset_hhmm == "17:39");
    assert(live.sun_today.daylight_min == 650);
    assert(live.sun_tomorrow.daylight_min == 649);
    assert(live.sun_tomorrow.daylight_delta_min == -1);
    assert(live.sun_today.max_altitude_deg > 44.0f && live.sun_today.max_altitude_deg < 47.0f);

    // Verify calendar rollover & offline NOAA calculation
    int ny = 0, nm = 0, nd = 0;
    hk_weather::OffsetCalendarDate(2026, 12, 31, 1, &ny, &nm, &nd);
    assert(ny == 2027 && nm == 1 && nd == 1);
    HkSunDay solstice;
    hk_weather::ComputeHkSunDay(2026, 6, 21, &solstice);
    assert(solstice.valid && !solstice.from_hko_api);
    assert(solstice.daylight_min > 800 && solstice.max_altitude_deg > 87.0f);
    std::printf("SUN TIMES (HKO SRS + NOAA HK) assertions PASSED! (Dec 5: %s-%s, Jun 21: %s-%s)\n",
                live.sun_today.sunrise_hhmm.c_str(), live.sun_today.sunset_hhmm.c_str(),
                solstice.sunrise_hhmm.c_str(), solstice.sunset_hhmm.c_str());

    HkDeviceStatus dev;
    dev.wifi_connected = true;
    dev.wifi_rssi = -54;
    dev.wifi_ssid = "HK-Home-2.4G";
    dev.ip_address = "192.168.1.42";
    dev.time_valid = true;
    dev.clock_hhmm = "20:05";
    dev.date_label = "12/05";
    dev.year = 2026;
    dev.month = 12;
    dev.day = 5;
    dev.battery_valid = true;
    dev.battery_percent = 86;
    dev.battery_mv = 4080;
    dev.charging = false;
    dev.home_district = static_cast<uint8_t>(HkDistrictId::kYauTsimMong);

    HkDashboardUi ui(fonts);
    HkCanvas canvas;
    HkUiState state;

    // Render all 5 live pages
    state.current_page = HkPage::kLocalWeather;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page1_local_live.png");

    state.current_page = HkPage::kNineDayForecast;
    state.fnd_chart_mode = false;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page2_9day_grid.png");

    state.fnd_chart_mode = true;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page2_9day_chart.png");

    state.current_page = HkPage::kDistrictMap;
    state.map_rainfall_mode = false;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page3_map_temp.png");

    state.current_page = HkPage::kHeavyRainThunder;
    state.storm_detail_mode = false;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page4_storm_calm.png");

    // Page 5 (TC): Storm Track Calm Season view + HKO TC Signal Scale (OK toggle)
    live.tc_track.checked = true;
    live.tc_track.check_time = "20:02";
    state.current_page = HkPage::kStormTrack;
    state.tc_detail_mode = false;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page5_storm_track_calm.png");

    state.tc_detail_mode = true;
    ui.RenderPage(canvas, live, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page5_storm_track_scale.png");
    state.tc_detail_mode = false;

    // 2. Test Severe Rainstorm & Thunderstorm Scenario (realistic HKO JSON payloads!)
    HkWeatherData storm = live;
    const std::string storm_rhrread = R"({
      "rainfall": {
        "data": [
          {"unit":"mm","place":"中西區","min":12,"max":28,"main":"FALSE"},
          {"unit":"mm","place":"東區","min":15,"max":35,"main":"FALSE"},
          {"unit":"mm","place":"葵青","min":20,"max":42,"main":"FALSE"},
          {"unit":"mm","place":"離島區","min":5,"max":18,"main":"FALSE"},
          {"unit":"mm","place":"北區","min":38,"max":65,"main":"FALSE"},
          {"unit":"mm","place":"西貢","min":45,"max":82,"main":"FALSE"},
          {"unit":"mm","place":"沙田","min":30,"max":58,"main":"FALSE"},
          {"unit":"mm","place":"南區","min":8,"max":22,"main":"FALSE"},
          {"unit":"mm","place":"大埔","min":35,"max":74,"main":"FALSE"},
          {"unit":"mm","place":"荃灣","min":18,"max":36,"main":"FALSE"},
          {"unit":"mm","place":"屯門","min":10,"max":25,"main":"FALSE"},
          {"unit":"mm","place":"灣仔","min":14,"max":29,"main":"FALSE"},
          {"unit":"mm","place":"元朗","min":22,"max":48,"main":"FALSE"},
          {"unit":"mm","place":"油尖旺","min":15,"max":32,"main":"FALSE"},
          {"unit":"mm","place":"深水埗","min":16,"max":31,"main":"FALSE"},
          {"unit":"mm","place":"九龍城","min":18,"max":38,"main":"FALSE"},
          {"unit":"mm","place":"黃大仙","min":24,"max":46,"main":"FALSE"},
          {"unit":"mm","place":"觀塘","min":20,"max":44,"main":"FALSE"}
        ],
        "startTime": "2026-08-18T14:45:00+08:00",
        "endTime": "2026-08-18T15:45:00+08:00"
      },
      "lightning": {
        "startTime": "2026-08-18T14:45:00+08:00",
        "endTime": "2026-08-18T15:45:00+08:00",
        "data": [
          {"place":"新界東","occur":true},
          {"place":"港島及九龍","occur":true},
          {"place":"大嶼山","occur":true}
        ]
      },
      "warningMessage": ["紅色暴雨警告信號現正生效。","雷暴警告現正生效。"],
      "icon": [65],
      "uvindex": {"data":[{"place":"京士柏","value":2,"desc":"低"}]},
      "updateTime": "2026-08-18T16:00:00+08:00",
      "temperature": {
        "data": [
          {"place":"香港天文台","value":26,"unit":"C"},
          {"place":"香港公園","value":25,"unit":"C"},
          {"place":"跑馬地","value":26,"unit":"C"},
          {"place":"筲箕灣","value":25,"unit":"C"},
          {"place":"黃竹坑","value":25,"unit":"C"},
          {"place":"深水埗","value":26,"unit":"C"},
          {"place":"九龍城","value":25,"unit":"C"},
          {"place":"黃大仙","value":25,"unit":"C"},
          {"place":"觀塘","value":25,"unit":"C"},
          {"place":"青衣","value":26,"unit":"C"},
          {"place":"荃灣城門谷","value":24,"unit":"C"},
          {"place":"屯門","value":26,"unit":"C"},
          {"place":"元朗公園","value":25,"unit":"C"},
          {"place":"打鼓嶺","value":24,"unit":"C"},
          {"place":"大埔","value":24,"unit":"C"},
          {"place":"沙田","value":25,"unit":"C"},
          {"place":"西貢","value":24,"unit":"C"},
          {"place":"長洲","value":26,"unit":"C"}
        ]
      },
      "humidity": {"data":[{"unit":"percent","value":96,"place":"香港天文台"}]}
    })";

    const std::string storm_warnsum = R"({
      "WRAIN": {"name":"暴雨警告信號","code":"WRAINR","type":"紅色","actionCode":"ISSUE","issueTime":"2026-08-18T15:30:00+08:00","updateTime":"2026-08-18T15:30:00+08:00"},
      "WTS": {"name":"雷暴警告","code":"WTS","actionCode":"EXTEND","issueTime":"2026-08-18T14:15:00+08:00","updateTime":"2026-08-18T15:40:00+08:00"},
      "WFNTSA": {"name":"新界北部水浸特別報告","code":"WFNTSA","actionCode":"ISSUE","issueTime":"2026-08-18T15:20:00+08:00","updateTime":"2026-08-18T15:20:00+08:00"}
    })";

    const std::string storm_winfo = R"({
      "details": [
        {
          "warningStatementCode": "WTS",
          "updateTime": "2026-08-18T15:40:00+08:00",
          "contents": [
            "雷暴警告",
            "天文台發出之雷暴警告有效時間延長至今日下午6時，預料香港廣泛地區有幾陣狂風雷暴，新界東部及大嶼山雨勢特別大。"
          ]
        },
        {
          "warningStatementCode": "WRAIN",
          "subtype": "WRAINR",
          "updateTime": "2026-08-18T15:30:00+08:00",
          "contents": [
            "紅色暴雨警告信號",
            "香港廣泛地區已錄得或預料會有每小時雨量超過50毫米的大雨，且雨勢可能持續。"
          ]
        }
      ]
    })";

    const std::string storm_swt = R"({
      "swt": [
        {
          "desc": "局部地區大雨提示：西貢區及大埔區的雨勢特別大，並已錄得或預料會有每小時雨量超過70毫米的大雨，有可能出現嚴重水浸。",
          "updateTime": "2026-08-18T15:45:00+08:00"
        }
      ]
    })";

    assert(hk_weather::ParseRhrreadJson(storm_rhrread, &storm));
    assert(hk_weather::ParseWarnsumJson(storm_warnsum, &storm));
    assert(hk_weather::ParseWarningInfoJson(storm_winfo, &storm));
    assert(hk_weather::ParseSwtJson(storm_swt, &storm));
    hk_weather::FinalizeWeatherData(&storm);

    assert(storm.rainstorm_level == 2);
    assert(storm.thunderstorm_active);
    assert(storm.nt_flood_active);
    assert(storm.local_heavy_rain_active);
    assert(storm.any_lightning);
    assert(storm.peak_rain_mm == 82);
    assert(storm.districts[static_cast<int>(HkDistrictId::kSaiKung)].heavy_rain_advisory);
    assert(storm.districts[static_cast<int>(HkDistrictId::kTaiPo)].heavy_rain_advisory);
    std::printf("STORM HKO JSON assertions PASSED! (rainstorm=%u, peak=%dmm)\n",
                storm.rainstorm_level, storm.peak_rain_mm);

    dev.clock_hhmm = "16:02";
    state.current_page = HkPage::kLocalWeather;
    ui.RenderPage(canvas, storm, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page1_local_storm.png");

    state.current_page = HkPage::kDistrictMap;
    state.map_rainfall_mode = true;
    ui.RenderPage(canvas, storm, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page3_map_rain_storm.png");

    state.current_page = HkPage::kHeavyRainThunder;
    state.storm_detail_mode = false;
    ui.RenderPage(canvas, storm, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page4_storm_active.png");

    state.storm_detail_mode = true;
    ui.RenderPage(canvas, storm, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page4_storm_detail.png");

    ui.RenderSettingsMenu(canvas, dev, 0);
    SaveCanvasPng(canvas, out_dir + "/settings_menu.png");

    ui.RenderDistrictPicker(canvas, 4);
    SaveCanvasPng(canvas, out_dir + "/district_picker.png");

    ui.RenderSplash(canvas, "正在連線 Wi-Fi：HK-Home-2.4G", "連接後將自動向香港天文台同步實時天氣");
    SaveCanvasPng(canvas, out_dir + "/splash.png");

    ui.RenderWifiPortalScreen(canvas, "ZECTRIX-HK-WX", "192.168.4.1",
                              "掃碼加入熱點後會自動彈出設定網頁 · 等待設定中…");
    SaveCanvasPng(canvas, out_dir + "/wifi_portal.png");

    ui.RenderShutdownScreen(canvas);
    SaveCanvasPng(canvas, out_dir + "/shutdown.png");

    // 3. Test Typhoon Signal No. 8 Northeast (TC8NE) + Black Rainstorm (WRAINB) + WTS + WL
    HkWeatherData typhoon = storm;
    const std::string t8_warnsum = R"({
      "WTCSGNL": {"name":"八號東北烈風或暴風信號","code":"TC8NE","actionCode":"ISSUE","issueTime":"2026-09-02T05:20:00+08:00","updateTime":"2026-09-02T05:20:00+08:00"},
      "WRAIN": {"name":"暴雨警告信號","code":"WRAINB","type":"黑色","actionCode":"ISSUE","issueTime":"2026-09-02T06:10:00+08:00","updateTime":"2026-09-02T06:10:00+08:00"},
      "WTS": {"name":"雷暴警告","code":"WTS","actionCode":"EXTEND","issueTime":"2026-09-02T04:00:00+08:00","updateTime":"2026-09-02T06:00:00+08:00"},
      "WL": {"name":"山泥傾瀉警告","code":"WL","actionCode":"ISSUE","issueTime":"2026-09-02T06:15:00+08:00","updateTime":"2026-09-02T06:15:00+08:00"}
    })";
    const std::string t8_flw = R"({
      "generalSituation": "超強颱風正逼近珠江口一帶。",
      "tcInfo": "在上午6時，超強颱風集結在香港之東南偏東約110公里，預料向西北移動，時速約18公里，靠近珠江口一帶。八號東北烈風或暴風信號現正生效。",
      "forecastPeriod": "本港地區今日天氣預測",
      "forecastDesc": "吹烈風至暴風程度東北風，離岸及高地達颶風程度。密雲，有頻密狂風大驟雨及雷暴。海有極巨浪及湧浪。",
      "outlook": "明日風勢逐步減弱，仍有大驟雨。",
      "updateTime": "2026-09-02T06:15:00+08:00"
    })";
    assert(hk_weather::ParseWarnsumJson(t8_warnsum, &typhoon));
    assert(hk_weather::ParseFlwJson(t8_flw, &typhoon));
    hk_weather::FinalizeWeatherData(&typhoon);
    assert(typhoon.typhoon_signal == 8);
    assert(typhoon.typhoon_code == "TC8NE");
    assert(typhoon.rainstorm_level == 3);
    assert(typhoon.landslip_active);
    assert(typhoon.severe_warning_active);
    assert(typhoon.warnings.size() == 4);
    assert(typhoon.warnings[0].code == "TC8NE");
    assert(typhoon.warnings[1].code == "WRAINB");
    std::printf("TYPHOON T8NE + BLACK RAIN assertions PASSED! (sig=%s)\n",
                typhoon.warning_signature.c_str());

    dev.clock_hhmm = "06:18";
    dev.storm_fast_poll_active = true;
    state.current_page = HkPage::kLocalWeather;
    ui.RenderPage(canvas, typhoon, dev, state);
    SaveCanvasPng(canvas, out_dir + "/page1_typhoon_t8.png");

    // 4. Render complete 21-emblem Official HKO Warning Signals Gallery (400x300)
    canvas.Clear(true);
    canvas.FillRect(0, 0, 400, 24, true);
    canvas.DrawText(fonts.f14, 8, 4, "香港天文台警告信號單色圖示總覽 (21款)", false);
    struct SigEntry { const char* key; const char* code; const char* label; };
    static constexpr SigEntry kAllSigs[21] = {
        {"WTCSGNL", "TC1",    "一號戒備"},
        {"WTCSGNL", "TC3",    "三號強風"},
        {"WTCSGNL", "TC8NE",  "八號東北"},
        {"WTCSGNL", "TC8SE",  "八號東南"},
        {"WTCSGNL", "TC8NW",  "八號西北"},
        {"WTCSGNL", "TC8SW",  "八號西南"},
        {"WTCSGNL", "TC9",    "九號烈風"},
        {"WTCSGNL", "TC10",   "十號颶風"},
        {"WRAIN",   "WRAINA", "黃色暴雨"},
        {"WRAIN",   "WRAINR", "紅色暴雨"},
        {"WRAIN",   "WRAINB", "黑色暴雨"},
        {"WTS",     "WTS",    "雷暴警告"},
        {"WMSGNL",  "WMSGNL", "強烈季候風"},
        {"WFNTSA",  "WFNTSA", "新界北水浸"},
        {"WL",      "WL",     "山泥傾瀉"},
        {"WFIRE",   "WFIREY", "黃色火災"},
        {"WFIRE",   "WFIRER", "紅色火災"},
        {"WHOT",    "WHOT",   "酷熱天氣"},
        {"WCOLD",   "WCOLD",  "寒冷天氣"},
        {"WFROST",  "WFROST", "霜凍警告"},
        {"WTMW",    "WTMW",   "海嘯警告"},
    };
    for (int i = 0; i < 21; ++i) {
        const int col = i % 3;
        const int row = i / 3;
        const int x = 8 + col * 130;
        const int y = 30 + row * 38;
        canvas.RoundRect(x, y, 124, 34, 4, true);
        hk_icons::DrawHkoWarningIcon(canvas, x + 5, y + 5, 24, kAllSigs[i].key, kAllSigs[i].code);
        canvas.DrawText(fonts.f12, x + 34, y + 4, kAllSigs[i].label, true);
        canvas.DrawText(fonts.f12, x + 34, y + 18, kAllSigs[i].code, true);
    }
    SaveCanvasPng(canvas, out_dir + "/hko_signals_gallery.png");

    // 5. Test Full English HKO Open Data API (lang=en) Parsing & Render Complete EN Suite
    HkWeatherData en_live;
    const std::string en_rhrread = R"({
      "rainfall": {
        "data": [
          {"unit":"mm","place":"Central & Western District","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Eastern District","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Kwai Tsing","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Islands District","max":0,"main":"FALSE"},
          {"unit":"mm","place":"North District","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Sai Kung","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Sha Tin","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Southern District","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Tai Po","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Tsuen Wan","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Tuen Mun","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Wan Chai","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Yuen Long","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Yau Tsim Mong","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Sham Shui Po","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Kowloon City","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Wong Tai Sin","max":0,"main":"FALSE"},
          {"unit":"mm","place":"Kwun Tong","max":0,"main":"FALSE"}
        ],
        "startTime": "2026-12-03T18:45:00+08:00",
        "endTime": "2026-12-03T19:45:00+08:00"
      },
      "icon": [51],
      "uvindex": {"data":[{"place":"King's Park","value":5,"desc":"Moderate"}]},
      "updateTime": "2026-12-03T20:02:00+08:00",
      "temperature": {
        "data": [
          {"place":"King's Park","value":22,"unit":"C"},
          {"place":"Hong Kong Observatory","value":23,"unit":"C"},
          {"place":"Hong Kong Park","value":22,"unit":"C"},
          {"place":"Happy Valley","value":23,"unit":"C"},
          {"place":"Shau Kei Wan","value":22,"unit":"C"},
          {"place":"Wong Chuk Hang","value":22,"unit":"C"},
          {"place":"Sham Shui Po","value":23,"unit":"C"},
          {"place":"Kowloon City","value":22,"unit":"C"},
          {"place":"Wong Tai Sin","value":22,"unit":"C"},
          {"place":"Kwun Tong","value":22,"unit":"C"},
          {"place":"Tsing Yi","value":23,"unit":"C"},
          {"place":"Tsuen Wan Shing Mun Valley","value":21,"unit":"C"},
          {"place":"Tuen Mun","value":23,"unit":"C"},
          {"place":"Yuen Long Park","value":22,"unit":"C"},
          {"place":"Ta Kwu Ling","value":20,"unit":"C"},
          {"place":"Tai Po","value":21,"unit":"C"},
          {"place":"Sha Tin","value":22,"unit":"C"},
          {"place":"Sai Kung","value":21,"unit":"C"},
          {"place":"Cheung Chau","value":23,"unit":"C"}
        ]
      },
      "humidity": {"data":[{"unit":"percent","value":68,"place":"Hong Kong Observatory"}]}
    })";

    const std::string en_flw = R"({
      "generalSituation": "A northeast monsoon is bringing generally fine and dry weather to the coast of Guangdong.",
      "forecastPeriod": "Weather forecast for tonight and tomorrow",
      "forecastDesc": "Mainly fine tonight. Sunny periods during the day tomorrow with moderate east to northeasterly winds, fresh offshore at times.",
      "outlook": "Mainly fine and dry over the weekend. Slightly cooler in the mornings early next week.",
      "updateTime": "2026-12-03T19:45:00+08:00"
    })";

    const std::string en_fnd = R"({
      "generalSituation": "Under the influence of the northeast monsoon, it will be generally fine and dry over southern China over the next few days. A replenishment of the monsoon will bring cooler mornings early next week.",
      "updateTime": "2026-12-03T16:30:00+08:00",
      "weatherForecast": [
        {"forecastDate":"20261204","week":"Friday","forecastWind":"East to northeast force 4, occasionally force 5 offshore.","forecastWeather":"Sunny periods. Dry during the day.","forecastMaxtemp":{"value":24},"forecastMintemp":{"value":19},"forecastMaxrh":{"value":80},"forecastMinrh":{"value":55},"ForecastIcon":51,"PSR":"Low"},
        {"forecastDate":"20261205","week":"Saturday","forecastWind":"Northeast force 4.","forecastWeather":"Sunny and dry.","forecastMaxtemp":{"value":25},"forecastMintemp":{"value":19},"forecastMaxrh":{"value":75},"forecastMinrh":{"value":50},"ForecastIcon":50,"PSR":"Low"},
        {"forecastDate":"20261206","week":"Sunday","forecastWind":"East force 4.","forecastWeather":"Mainly fine with sunny intervals.","forecastMaxtemp":{"value":24},"forecastMintemp":{"value":20},"forecastMaxrh":{"value":80},"forecastMinrh":{"value":55},"ForecastIcon":52,"PSR":"Low"},
        {"forecastDate":"20261207","week":"Monday","forecastWind":"East to northeast force 4 to 5.","forecastWeather":"Mainly cloudy with one or two light rain patches.","forecastMaxtemp":{"value":22},"forecastMintemp":{"value":18},"forecastMaxrh":{"value":85},"forecastMinrh":{"value":65},"ForecastIcon":62,"PSR":"Medium Low"},
        {"forecastDate":"20261208","week":"Tuesday","forecastWind":"North to northeast force 4 to 5.","forecastWeather":"Cloudy with a few showers.","forecastMaxtemp":{"value":21},"forecastMintemp":{"value":16},"forecastMaxrh":{"value":90},"forecastMinrh":{"value":70},"ForecastIcon":63,"PSR":"Medium High"},
        {"forecastDate":"20261209","week":"Wednesday","forecastWind":"Northeast force 4.","forecastWeather":"Sunny intervals with isolated showers.","forecastMaxtemp":{"value":22},"forecastMintemp":{"value":17},"forecastMaxrh":{"value":85},"forecastMinrh":{"value":60},"ForecastIcon":53,"PSR":"Medium"},
        {"forecastDate":"20261210","week":"Thursday","forecastWind":"East force 4.","forecastWeather":"Sunny periods.","forecastMaxtemp":{"value":23},"forecastMintemp":{"value":18},"forecastMaxrh":{"value":80},"forecastMinrh":{"value":55},"ForecastIcon":51,"PSR":"Low"},
        {"forecastDate":"20261211","week":"Friday","forecastWind":"East force 3 to 4.","forecastWeather":"Mainly fine.","forecastMaxtemp":{"value":24},"forecastMintemp":{"value":19},"forecastMaxrh":{"value":75},"forecastMinrh":{"value":50},"ForecastIcon":50,"PSR":"Low"},
        {"forecastDate":"20261212","week":"Saturday","forecastWind":"East to southeast force 3 to 4.","forecastWeather":"Sunny periods.","forecastMaxtemp":{"value":25},"forecastMintemp":{"value":20},"forecastMaxrh":{"value":80},"forecastMinrh":{"value":55},"ForecastIcon":51,"PSR":"Low"}
      ]
    })";

    assert(hk_weather::ParseRhrreadJson(en_rhrread, &en_live));
    assert(hk_weather::ParseFlwJson(en_flw, &en_live));
    assert(hk_weather::ParseFndJson(en_fnd, &en_live));
    assert(hk_weather::ParseSrsJson(srs_today_json, &en_live.sun_today));
    assert(hk_weather::ParseSrsJson(srs_tom_json, &en_live.sun_tomorrow));
    hk_weather::FinalizeWeatherData(&en_live);
    for (int i = 0; i < kHkDistrictCount; ++i) {
        assert(en_live.districts[i].temp_valid);
        assert(en_live.districts[i].rain_valid);
    }
    assert(en_live.districts[4].temp_c == 23);
    assert(en_live.districts[4].temp_station == "Hong Kong Observatory");
    assert(en_live.forecast[0].week_short == "Fri");
    assert(en_live.forecast[4].summary == "Cloudy & Showers");
    std::printf("ENGLISH HKO JSON (live) assertions PASSED! (YTM=%dC via %s)\n",
                en_live.districts[4].temp_c, en_live.districts[4].temp_station.c_str());

    // English Severe Rainstorm + Thunderstorm + NT Flood + Localized Heavy Rain
    HkWeatherData en_storm = en_live;
    const std::string en_storm_rhrread = R"({
      "rainfall": {
        "data": [
          {"unit":"mm","place":"Central & Western District","min":12,"max":28,"main":"FALSE"},
          {"unit":"mm","place":"Eastern District","min":15,"max":35,"main":"FALSE"},
          {"unit":"mm","place":"Kwai Tsing","min":20,"max":42,"main":"FALSE"},
          {"unit":"mm","place":"Islands District","min":5,"max":18,"main":"FALSE"},
          {"unit":"mm","place":"North District","min":38,"max":65,"main":"FALSE"},
          {"unit":"mm","place":"Sai Kung","min":45,"max":82,"main":"FALSE"},
          {"unit":"mm","place":"Sha Tin","min":30,"max":58,"main":"FALSE"},
          {"unit":"mm","place":"Southern District","min":8,"max":22,"main":"FALSE"},
          {"unit":"mm","place":"Tai Po","min":35,"max":74,"main":"FALSE"},
          {"unit":"mm","place":"Tsuen Wan","min":18,"max":36,"main":"FALSE"},
          {"unit":"mm","place":"Tuen Mun","min":10,"max":25,"main":"FALSE"},
          {"unit":"mm","place":"Wan Chai","min":14,"max":29,"main":"FALSE"},
          {"unit":"mm","place":"Yuen Long","min":22,"max":48,"main":"FALSE"},
          {"unit":"mm","place":"Yau Tsim Mong","min":15,"max":32,"main":"FALSE"},
          {"unit":"mm","place":"Sham Shui Po","min":16,"max":31,"main":"FALSE"},
          {"unit":"mm","place":"Kowloon City","min":18,"max":38,"main":"FALSE"},
          {"unit":"mm","place":"Wong Tai Sin","min":24,"max":46,"main":"FALSE"},
          {"unit":"mm","place":"Kwun Tong","min":20,"max":44,"main":"FALSE"}
        ],
        "startTime": "2026-08-18T14:45:00+08:00",
        "endTime": "2026-08-18T15:45:00+08:00"
      },
      "lightning": {
        "startTime": "2026-08-18T14:45:00+08:00",
        "endTime": "2026-08-18T15:45:00+08:00",
        "data": [
          {"place":"Eastern New Territories","occur":true},
          {"place":"Hong Kong Island and Kowloon","occur":true},
          {"place":"Lantau","occur":true}
        ]
      },
      "warningMessage": ["Red Rainstorm Warning Signal is in force.","Thunderstorm Warning is in force."],
      "icon": [65],
      "uvindex": {"data":[{"place":"King's Park","value":2,"desc":"Low"}]},
      "updateTime": "2026-08-18T16:00:00+08:00",
      "temperature": {
        "data": [
          {"place":"Hong Kong Observatory","value":26,"unit":"C"},
          {"place":"Hong Kong Park","value":25,"unit":"C"},
          {"place":"Happy Valley","value":26,"unit":"C"},
          {"place":"Shau Kei Wan","value":25,"unit":"C"},
          {"place":"Wong Chuk Hang","value":25,"unit":"C"},
          {"place":"Sham Shui Po","value":26,"unit":"C"},
          {"place":"Kowloon City","value":25,"unit":"C"},
          {"place":"Wong Tai Sin","value":25,"unit":"C"},
          {"place":"Kwun Tong","value":25,"unit":"C"},
          {"place":"Tsing Yi","value":26,"unit":"C"},
          {"place":"Tsuen Wan Shing Mun Valley","value":24,"unit":"C"},
          {"place":"Tuen Mun","value":26,"unit":"C"},
          {"place":"Yuen Long Park","value":25,"unit":"C"},
          {"place":"Ta Kwu Ling","value":24,"unit":"C"},
          {"place":"Tai Po","value":24,"unit":"C"},
          {"place":"Sha Tin","value":25,"unit":"C"},
          {"place":"Sai Kung","value":24,"unit":"C"},
          {"place":"Cheung Chau","value":26,"unit":"C"}
        ]
      },
      "humidity": {"data":[{"unit":"percent","value":96,"place":"Hong Kong Observatory"}]}
    })";
    const std::string en_storm_warnsum = R"({
      "WRAIN": {"name":"Rainstorm Warning Signal","code":"WRAINR","type":"Red","actionCode":"ISSUE","issueTime":"2026-08-18T15:30:00+08:00","updateTime":"2026-08-18T15:30:00+08:00"},
      "WTS": {"name":"Thunderstorm Warning","code":"WTS","actionCode":"EXTEND","issueTime":"2026-08-18T14:15:00+08:00","updateTime":"2026-08-18T15:40:00+08:00"},
      "WFNTSA": {"name":"Special Announcement on Flooding in the northern New Territories","code":"WFNTSA","actionCode":"ISSUE","issueTime":"2026-08-18T15:20:00+08:00","updateTime":"2026-08-18T15:20:00+08:00"}
    })";
    const std::string en_storm_winfo = R"({
      "details": [
        {
          "warningStatementCode": "WTS",
          "updateTime": "2026-08-18T15:40:00+08:00",
          "contents": [
            "Thunderstorm Warning",
            "The Thunderstorm Warning has been extended until 6:00 p.m. today. Squally thunderstorms are expected over Hong Kong with particularly heavy rain over Eastern New Territories and Lantau."
          ]
        },
        {
          "warningStatementCode": "WRAIN",
          "subtype": "WRAINR",
          "updateTime": "2026-08-18T15:30:00+08:00",
          "contents": [
            "Red Rainstorm Warning Signal",
            "Heavy rain has fallen or is expected to fall generally over Hong Kong, exceeding 50 millimetres in an hour, and is likely to continue."
          ]
        }
      ]
    })";
    const std::string en_storm_swt = R"({
      "swt": [
        {
          "desc": "Localized Heavy Rain Advisory: Particularly heavy rain is affecting Sai Kung and Tai Po, with hourly rainfall exceeding 70 mm and risk of serious flooding.",
          "updateTime": "2026-08-18T15:45:00+08:00"
        }
      ]
    })";

    assert(hk_weather::ParseRhrreadJson(en_storm_rhrread, &en_storm));
    assert(hk_weather::ParseWarnsumJson(en_storm_warnsum, &en_storm));
    assert(hk_weather::ParseWarningInfoJson(en_storm_winfo, &en_storm));
    assert(hk_weather::ParseSwtJson(en_storm_swt, &en_storm));
    hk_weather::FinalizeWeatherData(&en_storm);
    assert(en_storm.rainstorm_level == 2);
    assert(en_storm.thunderstorm_active);
    assert(en_storm.nt_flood_active);
    assert(en_storm.local_heavy_rain_active);
    assert(en_storm.any_lightning);
    assert(en_storm.peak_rain_mm == 82);
    assert(en_storm.districts[static_cast<int>(HkDistrictId::kSaiKung)].heavy_rain_advisory);
    assert(en_storm.districts[static_cast<int>(HkDistrictId::kTaiPo)].heavy_rain_advisory);
    std::printf("ENGLISH HKO JSON (storm) assertions PASSED! (rainstorm=%u, peak=%dmm)\n",
                en_storm.rainstorm_level, en_storm.peak_rain_mm);

    // English Typhoon T8NE + Black Rainstorm
    HkWeatherData en_typhoon = en_storm;
    const std::string en_t8_warnsum = R"({
      "WTCSGNL": {"name":"No. 8 Northeast Gale or Storm Signal","code":"TC8NE","actionCode":"ISSUE","issueTime":"2026-09-02T05:20:00+08:00","updateTime":"2026-09-02T05:20:00+08:00"},
      "WRAIN": {"name":"Rainstorm Warning Signal","code":"WRAINB","type":"Black","actionCode":"ISSUE","issueTime":"2026-09-02T06:10:00+08:00","updateTime":"2026-09-02T06:10:00+08:00"},
      "WTS": {"name":"Thunderstorm Warning","code":"WTS","actionCode":"EXTEND","issueTime":"2026-09-02T04:00:00+08:00","updateTime":"2026-09-02T06:00:00+08:00"},
      "WL": {"name":"Landslip Warning","code":"WL","actionCode":"ISSUE","issueTime":"2026-09-02T06:15:00+08:00","updateTime":"2026-09-02T06:15:00+08:00"}
    })";
    const std::string en_t8_flw = R"({
      "generalSituation": "A super typhoon is approaching the Pearl River Estuary.",
      "tcInfo": "At 6 a.m., the Super Typhoon was centred about 110 km east-southeast of Hong Kong and is forecast to move northwest at about 18 km/h. No. 8 Northeast Gale or Storm Signal is in force.",
      "forecastPeriod": "Weather forecast for today",
      "forecastDesc": "Gale to storm force northeasterly winds, reaching hurricane force offshore and on high ground. Overcast with frequent heavy squally showers and thunderstorms.",
      "outlook": "Winds will moderate gradually tomorrow with occasional heavy showers.",
      "updateTime": "2026-09-02T06:15:00+08:00"
    })";
    assert(hk_weather::ParseWarnsumJson(en_t8_warnsum, &en_typhoon));
    assert(hk_weather::ParseFlwJson(en_t8_flw, &en_typhoon));
    hk_weather::FinalizeWeatherData(&en_typhoon);
    assert(en_typhoon.typhoon_signal == 8);
    assert(en_typhoon.rainstorm_level == 3);
    assert(en_typhoon.landslip_active);
    std::printf("ENGLISH HKO JSON (typhoon) assertions PASSED! (sig=%s)\n",
                en_typhoon.warning_signature.c_str());

    // Render complete English E-Paper preview suite
    HkDeviceStatus en_dev = dev;
    en_dev.language = HkLanguage::kEn;
    en_dev.clock_hhmm = "20:05";
    en_dev.storm_fast_poll_active = false;

    state.current_page = HkPage::kLocalWeather;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page1_local_live.png");

    state.current_page = HkPage::kNineDayForecast;
    state.fnd_chart_mode = false;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page2_9day_grid.png");

    state.fnd_chart_mode = true;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page2_9day_chart.png");

    state.current_page = HkPage::kDistrictMap;
    state.map_rainfall_mode = false;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page3_map_temp.png");

    state.current_page = HkPage::kHeavyRainThunder;
    state.storm_detail_mode = false;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page4_storm_calm.png");

    // Page 5 (EN): Storm Track Calm Season view + HKO TC Signal Scale (OK toggle)
    en_live.tc_track.checked = true;
    en_live.tc_track.check_time = "20:02";
    state.current_page = HkPage::kStormTrack;
    state.tc_detail_mode = false;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page5_storm_track_calm.png");

    state.tc_detail_mode = true;
    ui.RenderPage(canvas, en_live, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page5_storm_track_scale.png");
    state.tc_detail_mode = false;

    en_dev.clock_hhmm = "16:02";
    en_dev.storm_fast_poll_active = true;
    state.current_page = HkPage::kDistrictMap;
    state.map_rainfall_mode = true;
    ui.RenderPage(canvas, en_storm, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page3_map_rain_storm.png");

    state.current_page = HkPage::kHeavyRainThunder;
    state.storm_detail_mode = false;
    ui.RenderPage(canvas, en_storm, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page4_storm_active.png");

    state.storm_detail_mode = true;
    ui.RenderPage(canvas, en_storm, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page4_storm_detail.png");

    en_dev.clock_hhmm = "06:18";
    state.current_page = HkPage::kLocalWeather;
    ui.RenderPage(canvas, en_typhoon, en_dev, state);
    SaveCanvasPng(canvas, out_dir + "/en_page1_typhoon_t8.png");

    en_dev.clock_hhmm = "20:05";
    en_dev.storm_fast_poll_active = false;
    ui.RenderSettingsMenu(canvas, en_dev, 1);
    SaveCanvasPng(canvas, out_dir + "/en_settings_menu.png");

    ui.RenderDistrictPicker(canvas, 4, HkLanguage::kEn);
    SaveCanvasPng(canvas, out_dir + "/en_district_picker.png");

    ui.RenderWifiPortalScreen(canvas, "ZECTRIX-HK-WX", "192.168.4.1",
                              "Scan Left QR to join AP · Setup opens automatically",
                              HkLanguage::kEn);
    SaveCanvasPng(canvas, out_dir + "/en_wifi_portal.png");

    ui.RenderShutdownScreen(canvas, HkLanguage::kEn);
    SaveCanvasPng(canvas, out_dir + "/en_shutdown.png");

    // 7. Unit tests for HKO HTTP Date header & ISO-8601 UTC epoch parsers
    {
        int64_t ep = 0;
        assert(hk_weather::ParseHttpDateUtc("Tue, 29 Dec 2026 16:16:43 GMT", &ep));
        assert(ep == 1798561003LL);  // 2026-12-30 00:16:43 HKT
        assert(hk_weather::ParseHttpDateUtc("Thu, 29 Feb 2024 00:00:00 GMT", &ep));
        assert(ep == 1709164800LL);
        assert(hk_weather::ParseHttpDateUtc("Wed, 31 Dec 2025 23:59:59 GMT", &ep));
        assert(ep == 1767225599LL);
        assert(hk_weather::ParseHttpDateUtc("Sun, 1 Mar 2026 08:05:09 GMT", &ep));
        assert(ep == 1772352309LL);
        assert(!hk_weather::ParseHttpDateUtc("invalid date", &ep));
        assert(!hk_weather::ParseHttpDateUtc("Tue, 29 Dec 2020 16:16:43 GMT", &ep));

        int64_t iso_ep = 0;
        assert(hk_weather::ParseIso8601EpochUtc("2026-12-30T00:16:43+08:00", &iso_ep));
        assert(iso_ep == 1798561003LL);
        assert(hk_weather::ParseIso8601EpochUtc("2026-12-29T16:16:43Z", &iso_ep));
        assert(iso_ep == 1798561003LL);
        assert(!hk_weather::ParseIso8601EpochUtc("bad-iso", &iso_ep));
        std::printf("HKO HTTP Date & ISO-8601 epoch parser assertions PASSED!\n");
    }

    // 8. Unit tests & PNG renders for Page 6 (天文及潮位: real HKO HLT, HHOT, MRS & ALL_en.csv)
    {
        const std::string hlt_json = R"JSON({"fields":["Month","Date","Time","Height(m)","Time","Height(m)","Time","Height(m)","Time","Height(m)"],"data":[["12","30","0143","2.08","0802","0.81","1531","1.77","1939","1.41"]]})JSON";
        const std::string hhot_json = R"JSON({"fields":["MM","DD","01","02","03","04","05","06","07","08","09","10","11","12","13","14","15","16","17","18","19","20","21","22","23","24"],"data":[["12","30","2.07","2.08","2.01","1.78","1.48","1.16","0.90","0.81","0.87","1.04","1.23","1.36","1.51","1.65","1.75","1.76","1.66","1.55","1.44","1.42","1.49","1.60","1.70","1.73"]]})JSON";
        const std::string mrs_json = R"JSON({"fields":["YYYY-MM-DD","RISE","TRAN.","SET"],"data":[["2026-12-30","","05:35","11:40"]]})JSON";
        const std::string live_csv =
            "\xEF\xBB\xBFTide Station,Date,Time,Height(m)\r\n"
            "Quarry Bay,2026-12-30,13:20,1.64\r\n"
            "Shek Pik,2026-12-30,13:20,1.74\r\n"
            "Tsim Bei Tsui,2026-12-30,13:20,1.95\r\n"
            "Tai Miu Wan,2026-12-30,13:20,1.67\r\n"
            "Tai Po Kau,2026-12-30,13:20,1.62\r\n"
            "Tai O,2026-12-30,13:20,1.87\r\n"
            "Waglan Island,2026-12-30,13:20,-------\r\n";

        assert(hk_weather::ParseHltJson(hlt_json, "QUB", 2026, &live.astro_tide));
        assert(hk_weather::ParseHhotJson(hhot_json, "QUB", 2026, &live.astro_tide));
        assert(hk_weather::ParseMrsJson(mrs_json, &live.astro_tide.moon_today));
        assert(hk_weather::ParseLiveTideCsv(live_csv, &live.astro_tide));

        assert(live.astro_tide.has_hlt && live.astro_tide.extreme_count == 4);
        assert(live.astro_tide.extremes[0].is_high && live.astro_tide.extremes[0].time_hhmm == "01:43");
        assert(!live.astro_tide.extremes[1].is_high && live.astro_tide.extremes[1].time_hhmm == "08:02");
        assert(live.astro_tide.extremes[2].is_high && live.astro_tide.extremes[2].time_hhmm == "15:31");
        assert(!live.astro_tide.extremes[3].is_high && live.astro_tide.extremes[3].time_hhmm == "19:39");
        assert(live.astro_tide.has_hhot && live.astro_tide.hourly_m[0] > 2.0f && live.astro_tide.hourly_m[7] < 0.85f);
        assert(live.astro_tide.moon_today.from_hko_api);
        assert(live.astro_tide.moon_today.moonrise_hhmm.empty());  // No moonrise day handled cleanly
        assert(live.astro_tide.moon_today.transit_hhmm == "05:35");
        assert(live.astro_tide.moon_today.moonset_hhmm == "11:40");
        assert(live.astro_tide.moon_today.phase_index == 6);  // Last Quarter on 2026-12-30
        assert(live.astro_tide.has_live_tides && live.astro_tide.live_stations[0].valid);
        assert(live.astro_tide.live_stations[6].maintenance && !live.astro_tide.live_stations[6].valid);

        float eval_h = 0.0f;
        int trend = 0;
        assert(hk_weather::EvaluateAstroTideAtMinute(live.astro_tide, 13 * 60 + 20, &eval_h, &trend));
        assert(eval_h > 1.50f && eval_h < 1.65f && trend > 0);  // Rising toward 15:31 high tide

        // Verify district -> nearest tide station mapping
        assert(NearestTideStationForDistrict(static_cast<int>(HkDistrictId::kYauTsimMong)) == 0);  // QUB
        assert(NearestTideStationForDistrict(static_cast<int>(HkDistrictId::kTaiPo)) == 1);        // TPK
        assert(NearestTideStationForDistrict(static_cast<int>(HkDistrictId::kSaiKung)) == 2);      // TMW
        assert(NearestTideStationForDistrict(static_cast<int>(HkDistrictId::kYuenLong)) == 3);     // TBT
        assert(NearestTideStationForDistrict(static_cast<int>(HkDistrictId::kIslands)) == 5);      // TAO

        // Render Page 6 previews (TC + EN, Mode 0 Tide Waveform & Moon + Mode 1 7-Stations & Astro)
        HkDeviceStatus p6_dev = dev;
        p6_dev.year = 2026;
        p6_dev.month = 12;
        p6_dev.day = 30;
        p6_dev.clock_hhmm = "13:20";
        p6_dev.date_label = "12/30";
        p6_dev.language = HkLanguage::kTc;

        HkUiState p6_state;
        p6_state.current_page = HkPage::kAstroTide;
        p6_state.tide_stations_mode = false;
        ui.RenderPage(canvas, live, p6_dev, p6_state);
        SaveCanvasPng(canvas, out_dir + "/page6_astro_tide_wave.png");

        p6_state.tide_stations_mode = true;
        ui.RenderPage(canvas, live, p6_dev, p6_state);
        SaveCanvasPng(canvas, out_dir + "/page6_astro_tide_stations.png");

        en_live.astro_tide = live.astro_tide;
        p6_dev.language = HkLanguage::kEn;
        p6_state.tide_stations_mode = false;
        ui.RenderPage(canvas, en_live, p6_dev, p6_state);
        SaveCanvasPng(canvas, out_dir + "/en_page6_astro_tide_wave.png");

        p6_state.tide_stations_mode = true;
        ui.RenderPage(canvas, en_live, p6_dev, p6_state);
        SaveCanvasPng(canvas, out_dir + "/en_page6_astro_tide_stations.png");

        std::printf("PAGE 6 (HKO HLT + HHOT + MRS + Live Tide CSV + Meeus Moon) assertions PASSED!\n");
    }

    // 9. Unit tests & PNG renders for Page 5 (風暴路徑圖: HKO tc_list.xml + hko_tctrack_{id}.xml)
    {
        // Calm-season empty XML list
        std::vector<hk_weather::HkTcListEntry> empty_list;
        assert(hk_weather::ParseTcListXml(
            "<?xml version=\"1.0\" encoding=\"utf-8\"?><TropicalCycloneList></TropicalCycloneList>",
            &empty_list));
        assert(empty_list.empty());
        assert(!hk_weather::ParseTcListXml("<html>Not XML</html>", &empty_list));

        // Active tropical cyclone list (exact HKO schema)
        const std::string tc_list_xml = R"XML(<?xml version="1.0" encoding="utf-8"?>
<TropicalCycloneList>
  <TropicalCyclone>
    <TropicalCycloneID>2618</TropicalCycloneID>
    <TropicalCycloneChineseName>玉兔</TropicalCycloneChineseName>
    <TropicalCycloneEnglishName>YUTU</TropicalCycloneEnglishName>
    <TropicalCycloneURL>https://www.weather.gov.hk/wxinfo/currwx/hko_tctrack_2618.xml</TropicalCycloneURL>
  </TropicalCyclone>
</TropicalCycloneList>)XML";

        std::vector<hk_weather::HkTcListEntry> entries;
        assert(hk_weather::ParseTcListXml(tc_list_xml, &entries));
        assert(entries.size() == 1);
        assert(entries[0].id == "2618");
        assert(entries[0].tc_name == "玉兔");
        assert(entries[0].en_name == "YUTU");
        assert(entries[0].track_url == "https://www.weather.gov.hk/wxinfo/currwx/hko_tctrack_2618.xml");

        // Realistic South China Sea approaching Super Typhoon track XML (UTC timestamps -> HKT)
        const std::string tc_track_xml = R"XML(<?xml version="1.0" encoding="utf-8"?>
<TropicalCycloneTrack>
  <BulletinHeader>
    <BulletinName>Tropical Cyclone Track Information</BulletinName>
    <BulletinType>TCTI</BulletinType>
    <BulletinTime>2026-09-02T05:00:00+08:00</BulletinTime>
  </BulletinHeader>
  <WeatherReport>
    <TropicalCycloneName>YUTU</TropicalCycloneName>
    <PastInformation>
      <Index>1</Index>
      <Intensity>Super Typhoon</Intensity>
      <MaximumWind>195km/h</MaximumWind>
      <Time>2026-08-30T18:00:00+00:00</Time>
      <Latitude>17.80N</Latitude>
      <Longitude>124.20E</Longitude>
    </PastInformation>
    <PastInformation>
      <Index>2</Index>
      <Latitude>18.45N</Latitude>
      <Longitude>122.40E</Longitude>
    </PastInformation>
    <PastInformation>
      <Index>3</Index>
      <Intensity>Super Typhoon</Intensity>
      <MaximumWind>185km/h</MaximumWind>
      <Time>2026-08-31T18:00:00+00:00</Time>
      <Latitude>19.10N</Latitude>
      <Longitude>120.50E</Longitude>
    </PastInformation>
    <PastInformation>
      <Index>4</Index>
      <Intensity>Severe Typhoon</Intensity>
      <MaximumWind>175km/h</MaximumWind>
      <Time>2026-09-01T06:00:00+00:00</Time>
      <Latitude>20.00N</Latitude>
      <Longitude>118.40E</Longitude>
    </PastInformation>
    <PastInformation>
      <Index>5</Index>
      <Latitude>20.85N</Latitude>
      <Longitude>116.80E</Longitude>
    </PastInformation>
    <AnalysisInformation>
      <Index>1</Index>
      <Intensity>Super Typhoon</Intensity>
      <MaximumWind>185km/h</MaximumWind>
      <Time>2026-09-01T21:00:00+00:00</Time>
      <Latitude>21.60N</Latitude>
      <Longitude>115.20E</Longitude>
    </AnalysisInformation>
    <ForecastInformation>
      <Index>1</Index>
      <Latitude>22.05N</Latitude>
      <Longitude>114.40E</Longitude>
    </ForecastInformation>
    <ForecastInformation>
      <Index>2</Index>
      <Intensity>Severe Typhoon</Intensity>
      <MaximumWind>165km/h</MaximumWind>
      <Time>2026-09-02T09:00:00+00:00</Time>
      <Latitude>22.40N</Latitude>
      <Longitude>113.50E</Longitude>
    </ForecastInformation>
    <ForecastInformation>
      <Index>3</Index>
      <Intensity>Typhoon</Intensity>
      <MaximumWind>120km/h</MaximumWind>
      <Time>2026-09-02T21:00:00+00:00</Time>
      <Latitude>23.10N</Latitude>
      <Longitude>111.60E</Longitude>
    </ForecastInformation>
    <ForecastInformation>
      <Index>4</Index>
      <Intensity>Severe Tropical Storm</Intensity>
      <MaximumWind>90km/h</MaximumWind>
      <Time>2026-09-03T09:00:00+00:00</Time>
      <Latitude>23.70N</Latitude>
      <Longitude>109.70E</Longitude>
    </ForecastInformation>
    <ForecastInformation>
      <Index>5</Index>
      <Intensity>Tropical Depression</Intensity>
      <MaximumWind>--</MaximumWind>
      <Time>2026-09-04T09:00:00+00:00</Time>
      <Latitude>24.10N</Latitude>
      <Longitude>107.80E</Longitude>
    </ForecastInformation>
  </WeatherReport>
</TropicalCycloneTrack>)XML";

        HkWeatherData::TcStorm storm_parsed;
        assert(hk_weather::ParseTcTrackXml(tc_track_xml, entries[0].id,
                                           entries[0].tc_name, entries[0].en_name,
                                           &storm_parsed));
        assert(storm_parsed.valid);
        assert(storm_parsed.bulletin_time == "09/02 05:00");
        assert(storm_parsed.current.time_hkt_short == "09/02 05:00");
        assert(storm_parsed.current.intensity == 7);  // Super Typhoon
        assert(storm_parsed.current.wind_kmh == 185);
        assert(storm_parsed.past.size() == 5);
        assert(storm_parsed.past[0].is_key_fix && storm_parsed.past[0].time_hkt_short == "08/31 02:00");
        assert(!storm_parsed.past[1].is_key_fix);  // Interpolated spline point
        assert(storm_parsed.forecast.size() == 5);
        assert(!storm_parsed.forecast[0].is_key_fix);
        assert(storm_parsed.forecast[1].is_key_fix && storm_parsed.forecast[1].time_hkt_short == "09/02 17:00");
        assert(storm_parsed.forecast[4].wind_kmh == 0);  // "--" -> 0
        assert(storm_parsed.dist_hk_km > 100 && storm_parsed.dist_hk_km < 160);
        assert(storm_parsed.cpa_km < 80);  // Direct approach near Pearl River Estuary
        assert(DistanceKmFromHk(22.3019f, 114.1742f) == 0);
        const int east_km = DistanceKmFromHk(22.3019f, 118.0f);
        assert(east_km > 380 && east_km < 410);

        // Attach parsed storm to TC & EN typhoon datasets (which already carry TC8NE & flw_tc_info)
        typhoon.tc_track.checked = true;
        typhoon.tc_track.check_time = "06:15";
        typhoon.tc_track.storms.clear();
        typhoon.tc_track.storms.push_back(storm_parsed);

        en_typhoon.tc_track = typhoon.tc_track;

        HkDeviceStatus tc_dev = dev;
        tc_dev.year = 2026;
        tc_dev.month = 9;
        tc_dev.day = 2;
        tc_dev.date_label = "09/02";
        tc_dev.clock_hhmm = "06:18";
        tc_dev.storm_fast_poll_active = true;
        tc_dev.language = HkLanguage::kTc;

        HkUiState tc_state;
        tc_state.current_page = HkPage::kStormTrack;
        tc_state.tc_detail_mode = false;
        ui.RenderPage(canvas, typhoon, tc_dev, tc_state);
        SaveCanvasPng(canvas, out_dir + "/page5_storm_track_active.png");

        tc_state.tc_detail_mode = true;
        ui.RenderPage(canvas, typhoon, tc_dev, tc_state);
        SaveCanvasPng(canvas, out_dir + "/page5_storm_track_detail.png");

        tc_dev.language = HkLanguage::kEn;
        tc_state.tc_detail_mode = false;
        ui.RenderPage(canvas, en_typhoon, tc_dev, tc_state);
        SaveCanvasPng(canvas, out_dir + "/en_page5_storm_track_active.png");

        tc_state.tc_detail_mode = true;
        ui.RenderPage(canvas, en_typhoon, tc_dev, tc_state);
        SaveCanvasPng(canvas, out_dir + "/en_page5_storm_track_detail.png");

        std::printf("PAGE 5 (HKO TC Track XML + SCS Coastlines + CPA) assertions PASSED! (dist=%dkm, cpa=%dkm)\n",
                    storm_parsed.dist_hk_km, storm_parsed.cpa_km);
    }

    return 0;
}
