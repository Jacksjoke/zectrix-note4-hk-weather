#!/usr/bin/env python3
"""Generate embedded Hong Kong Traditional Chinese .zfont bitmap fonts for ZECTRIX NOTE 4."""

import os
import subprocess
import tempfile

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.dirname(SCRIPT_DIR)
ASSETS_DIR = os.path.join(PROJECT_DIR, "main", "assets")
RASTER_SRC = os.path.join(SCRIPT_DIR, "rasterize_zfont.mm")

HK_EXTRA_CHARS = (
    # Hong Kong districts, HKO stations, landmarks, islands & local words
    "赤鱲角滘西洲鰂魚涌筲箕灣荃灣葵青昂坪打鼓嶺黃竹坑大美督"
    "流浮山濕地公園水邊圍石崗大埔墟北潭涌將軍澳清水灣橫瀾島"
    "長洲坪洲上水粉嶺沙頭角船灣塔門西貢梅窩大澳東涌青衣馬灣"
    "深水埗旺角油麻地尖沙咀京士柏何文田九龍城啟德黃大仙慈雲山"
    "鑽石山觀塘藍田中西區堅尼地城薄扶林香港仔赤柱跑馬地灣仔"
    "銅鑼灣北角太古柴灣小西灣鴨脷洲南丫島蒲苔島鶴咀大帽山"
    "可觀城門谷飛鵝山獅子山摩星嶺吐露港后海灣大鵬灣離島"
    # Meteorological & HKO advisory terms
    "晴陰雲雨驟雷暴霧靄霾霞虹霜露雹雪冰凍冷涼暖熱酷暑濕乾燥"
    "風颱颶熱帶氣旋季候風氣壓鋒槽脊漩渦浪湧潮漲退浸氾濫傾瀉"
    "塌樹棚架泛濫局部廣泛驟降驟升間中短暫頗大強勁烈風暴風颶風"
    "警告生效取消維持延長預料預測展望概況紫外線毫米百分率度"
    "黃色紅色黑色暴雨山泥傾瀉新界北部水浸特別報告天氣提示"
    "天文台本區九天預報十八區地圖大雨雷暴區域資訊更新離線配網"
    "星期一二三四五六日週上下頁切換選單設定確認返回關機電量充電"
    "最高最低溫濕度降雨機率能見度風向偏東北西南和緩清勁離岸高地"
    "無正常平穩錄得偵測閃電影響範圍排行詳情概覽走勢模式氣溫雨量"
    # Fullwidth & CJK punctuation
    "，。、：；！？（）「」『』《》【】—–…·～－／＋％℃℉　"
    # Page numbers & UI symbols
    "①②③④⑤⑥⑦⑧⑨°±×÷≥≤→←↑↓▲▼▶◀◄►●○◐◆■□▪▫›‹⚠⚡"
)

NUM_CHARS = "0123456789-+./°C%: "


def collect_hk_codepoints():
    cps = set()
    # Printable ASCII
    for c in range(0x20, 0x7F):
        cps.add(c)
    # Big5 Level 1 common Traditional Chinese (5401 chars)
    for hi in range(0xA4, 0xC7):
        for lo in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
            if hi == 0xC6 and lo > 0x7E:
                continue
            try:
                ch = bytes([hi, lo]).decode("big5hkscs")
                if len(ch) == 1:
                    cps.add(ord(ch))
            except Exception:
                pass
    # HK & HKO extra characters + punctuation + symbols
    for ch in HK_EXTRA_CHARS:
        cps.add(ord(ch))
    return sorted(cps)


def main():
    os.makedirs(ASSETS_DIR, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        bin_path = os.path.join(tmp, "rasterize_zfont")
        subprocess.check_call([
            "clang++", "-O2", "-std=c++17", "-fobjc-arc",
            RASTER_SRC,
            "-framework", "Foundation",
            "-framework", "CoreGraphics",
            "-framework", "CoreText",
            "-o", bin_path,
        ])

        hk_cp_path = os.path.join(tmp, "hk_codepoints.txt")
        with open(hk_cp_path, "w") as f:
            for cp in collect_hk_codepoints():
                f.write(f"{cp:x}\n")

        num_cp_path = os.path.join(tmp, "num_codepoints.txt")
        with open(num_cp_path, "w") as f:
            for cp in sorted(set(ord(c) for c in NUM_CHARS)):
                f.write(f"{cp:x}\n")

        specs = [
            # (font_name, size_px, threshold, cp_file, out_name)
            ("PingFangHK-Medium", "12", "112", hk_cp_path, "font_hk_12.zfont"),
            ("PingFangHK-Medium", "14", "118", hk_cp_path, "font_hk_14.zfont"),
            ("PingFangHK-Semibold", "16", "122", hk_cp_path, "font_hk_16.zfont"),
            ("HelveticaNeue-Bold", "42", "128", num_cp_path, "font_num_42.zfont"),
        ]
        for font_name, size_px, threshold, cp_file, out_name in specs:
            out_path = os.path.join(ASSETS_DIR, out_name)
            subprocess.check_call([
                bin_path, font_name, size_px, threshold, cp_file, out_path
            ])


if __name__ == "__main__":
    main()
