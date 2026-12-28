idf_component_register(
    SRCS "iz2s_installer.c" "upstream/transport.c" "upstream/civ7.c"
         "upstream/pc_installer.c" "upstream/ldn_tcp.c" "upstream/bridge.c"
         "upstream/ldn_keys.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "upstream" "${PROJECT_DIR}/main"
    REQUIRES esp_wifi esp_netif esp_event esp_timer esp_driver_gpio
             wpa_supplicant mbedtls lwip iz2s_storage esp_driver_usb_serial_jtag)
