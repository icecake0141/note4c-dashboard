if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/tones.c")
    set(tone_sources "tones.c")
    set(tone_components esp_driver_i2c esp_driver_i2s esp_codec_dev)
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/weather.c")
    set(weather_sources "weather.c" "feeds.c" "weather_view.c")
    set(weather_components esp_wifi esp_netif esp_event nvs_flash esp_http_client mbedtls lwip)
endif()
idf_component_register(
    SRCS "device.c" "offline.c" "panel.c" "battery.c" ${weather_sources} ${tone_sources}
         "../controller.c" "../terminal.c" "../vocabulary.c" "../datetime_ui.c"
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_spi esp_driver_ledc esp_timer
                  esp_hw_support esp_hal_usb nvs_flash ${weather_components} ${tone_components}
    INCLUDE_DIRS ".."
    EMBED_FILES "cards.bin" "menu.bin")
target_compile_definitions(${COMPONENT_LIB} PRIVATE N4C_NO_AUDIO)
if(tone_sources)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE N4C_TONES)
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/menu_lut.h")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE N4C_DASHBOARD)
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/room_settings.h")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE N4C_ROOM_SETTINGS)
endif()
if(weather_sources)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE N4C_WEATHER)
endif()
