set(srcs "main.cpp")
set(reqs led_driver nvs_flash spi_flash esp_driver_uart)

# Matter joins the build only when ESP_MATTER_PATH is exported. Until the
# Matter layer is written this is just forward wiring.
if(DEFINED ENV{ESP_MATTER_PATH})
    list(APPEND reqs esp_matter esp_matter_console chip)
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "."
                       REQUIRES ${reqs})

# C++23 for std::expected. Overrides the build-wide gnu++17 esp-matter sets.
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_23)

if(DEFINED ENV{ESP_MATTER_PATH})
    # esp_matter.h and the CHIP headers below it require this define.
    target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H")
endif()
