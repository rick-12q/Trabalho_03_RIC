idf_component_register(
    SRCS "main.cpp" "app_commands.cpp"
    INCLUDE_DIRS "." "${CMAKE_CURRENT_LIST_DIR}/../../.."
    REQUIRES inmp441 rgb_led voice_engine
             esp_driver_gpio esp_wifi esp_event esp_netif nvs_flash
             esp_http_client json esp_timer esp_hw_support
)
