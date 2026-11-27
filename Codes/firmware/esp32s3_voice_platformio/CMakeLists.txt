cmake_minimum_required(VERSION 3.16)

# Reuse the original INMP441, RGB LED and ESP-SR components from Codes_ESP.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../../Codes_ESP/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32s3_voice_panel)
