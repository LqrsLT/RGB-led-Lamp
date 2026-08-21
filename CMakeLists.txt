# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

# Target must be known before the project include.
set(IDF_TARGET "esp32s3")

# --- esp-matter SDK wiring (optional until Matter lands) ---
# With ESP_MATTER_PATH exported (`source ~/esp-matter/export.sh`) the Matter
# components and their sdkconfig block join the build. Without it the project
# still builds as a plain ESP-IDF app, so a bare `idf.py build` works today.
if(DEFINED ENV{ESP_MATTER_PATH})
    set(ESP_MATTER_PATH $ENV{ESP_MATTER_PATH})
    set(MATTER_SDK_PATH ${ESP_MATTER_PATH}/connectedhomeip/connectedhomeip)
    list(APPEND EXTRA_COMPONENT_DIRS
        "${ESP_MATTER_PATH}/components"
        "${MATTER_SDK_PATH}/config/esp32/components")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.defaults.matter")
    message(STATUS "esp-matter found at ${ESP_MATTER_PATH} - building with Matter")
else()
    message(STATUS "ESP_MATTER_PATH not set - building without Matter")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(RGBLedLamp)

if(DEFINED ENV{ESP_MATTER_PATH})
    # connectedhomeip build flags (mirrors esp-matter/examples/light/CMakeLists.txt).
    idf_build_set_property(CXX_COMPILE_OPTIONS "-std=gnu++17;-Os;-DCHIP_HAVE_CONFIG_H;-Wno-overloaded-virtual" APPEND)
    idf_build_set_property(C_COMPILE_OPTIONS "-Os" APPEND)
    idf_build_set_property(COMPILE_OPTIONS "-Wno-format-nonliteral;-Wno-format-security" APPEND)
endif()
