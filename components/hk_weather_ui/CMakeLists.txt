idf_component_register(
    SRCS
        "hk_canvas.cc"
        "hk_icons.cc"
        "hk_map_data.cc"
        "hk_qrcode.cc"
        "hk_weather_parser.cc"
        "hk_dashboard_ui.cc"
    INCLUDE_DIRS "include"
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
