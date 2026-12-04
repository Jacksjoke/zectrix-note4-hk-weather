idf_component_register(
    SRCS
        "app_main.cc"
        "wifi_portal.cc"
        "hko_client.cc"
    INCLUDE_DIRS "."
    REQUIRES
        zectrix_epd
        zectrix_board
        hk_weather_ui
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_http_client
        esp_http_server
        esp-tls
        mbedtls
        lwip
        esp_timer
    EMBED_FILES
        "assets/font_hk_12.zfont"
        "assets/font_hk_14.zfont"
        "assets/font_hk_16.zfont"
        "assets/font_num_42.zfont"
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
