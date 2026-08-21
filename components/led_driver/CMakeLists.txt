idf_component_register(SRCS "led_driver.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_ledc)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_23)
