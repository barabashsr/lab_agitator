idf_component_register(SRCS "main.cpp" "temperature.cpp" INCLUDE_DIRS "." REQUIRES esp_driver_gpio esp_driver_gptimer esp_driver_i2c nvs_flash esp_timer)
if(AGITATOR_DEVKIT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AGITATOR_DEVKIT)
endif()
