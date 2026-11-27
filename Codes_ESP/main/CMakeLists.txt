idf_component_register(
    SRCS "main.cpp" "app_commands.cpp"
    INCLUDE_DIRS "."
    REQUIRES inmp441 rgb_led voice_engine esp_driver_gpio
)
