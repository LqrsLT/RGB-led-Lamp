set(srcs "main.cpp" "lamp_state.cpp" "lamp_console.cpp")
set(reqs led_driver nvs_flash spi_flash console esp_driver_gpio)

# Matter joins the build only when ESP_MATTER_PATH is exported. Without it the
# lamp is the same firmware minus the Matter endpoint, driven from the console.
if(DEFINED ENV{ESP_MATTER_PATH})
    list(APPEND srcs "matter_handler.cpp")
    list(APPEND reqs esp_matter esp_matter_console chip)
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "."
                       REQUIRES ${reqs})

# C++23 for std::expected. This has to be a source level flag: with Matter in the build,
# esp-matter appends a build wide -std=gnu++17 that lands after anything set on the target,
# and the last -std on the command line is the one that counts.
set_source_files_properties(${srcs} PROPERTIES COMPILE_OPTIONS "-std=gnu++23")

if(DEFINED ENV{ESP_MATTER_PATH})
    # esp_matter.h and the CHIP headers below it require CHIP_HAVE_CONFIG_H.
    # LAMP_MATTER_ENABLED is ours: it is what the code tests to know whether the
    # Matter layer is compiled in.
    target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H" "-DLAMP_MATTER_ENABLED=1")
endif()
