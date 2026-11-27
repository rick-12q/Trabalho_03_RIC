idf_component_register(
    SRCS "inmp441.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2s
    PRIV_REQUIRES esp_timer
)
