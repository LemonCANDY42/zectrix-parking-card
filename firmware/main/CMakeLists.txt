idf_component_register(SRCS "app_main.cc" "access_screen.cc" "ui_text.cc" "clock_screen.cc" "power_history.cc" "power_policy.cc" "power_led.cc" "power_estimate.cc" "status_overlay.cc" "store.cc" "network.cc" "network_profiles.cc" "ble.cc"
    INCLUDE_DIRS "."
    REQUIRES note4_core zectrix_board zectrix_epd zectrix_canvas zectrix_self_test
      esp_http_server esp_https_server esp_wifi esp_netif nvs_flash esp_timer esp_driver_gpio
      esp_driver_ledc esp_driver_usb_serial_jtag esp_system esp_hw_support json mbedtls bt littlefs mdns qrcode
    EMBED_FILES "web.html.gz" "font-body.woff2" "font-heading.woff2")
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wframe-larger-than=4096)

# Direct access to the pinned encoder avoids credential logging in its wrapper.
idf_component_get_property(qrcode_dir espressif__qrcode COMPONENT_DIR)
target_include_directories(${COMPONENT_LIB} PRIVATE "${qrcode_dir}")

set(NOTE4_TLS_DIR "" CACHE PATH "Private per-device TLS material directory")
if(NOTE4_TLS_DIR)
  target_add_binary_data(${COMPONENT_LIB} "${NOTE4_TLS_DIR}/server.pem" TEXT RENAME_TO note4_server_cert)
  target_add_binary_data(${COMPONENT_LIB} "${NOTE4_TLS_DIR}/server.key" TEXT RENAME_TO note4_server_key)
  target_add_binary_data(${COMPONENT_LIB} "${NOTE4_TLS_DIR}/note4.mobileconfig" BINARY RENAME_TO note4_profile)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE NOTE4_LOCAL_HTTPS=1)
endif()
