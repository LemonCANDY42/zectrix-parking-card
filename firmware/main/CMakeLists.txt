idf_component_register(SRCS "app_main.cc" "access_screen.cc" "ui_text.cc" "clock_screen.cc" "power_history.cc" "power_policy.cc" "power_led.cc" "store.cc" "network.cc" "network_profiles.cc" "ble.cc"
    INCLUDE_DIRS "."
    REQUIRES note4_core zectrix_board zectrix_epd zectrix_canvas zectrix_self_test
      esp_http_server esp_wifi esp_netif nvs_flash esp_timer esp_driver_gpio
      esp_driver_ledc esp_driver_usb_serial_jtag esp_system esp_hw_support json mbedtls bt littlefs mdns qrcode
    EMBED_FILES "web.html.gz")
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wframe-larger-than=4096)

# Direct access to the pinned encoder avoids credential logging in its wrapper.
idf_component_get_property(qrcode_dir espressif__qrcode COMPONENT_DIR)
target_include_directories(${COMPONENT_LIB} PRIVATE "${qrcode_dir}")
