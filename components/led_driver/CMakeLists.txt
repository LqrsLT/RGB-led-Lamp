idf_component_register(SRCS "led_driver.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_ledc)

# C++23 for std::expected. This has to be a source level flag: with Matter in the build,
# esp-matter appends a build wide -std=gnu++17 that lands after anything set on the target,
# and the last -std on the command line is the one that counts.
set_source_files_properties("led_driver.cpp" PROPERTIES COMPILE_OPTIONS "-std=gnu++23")
