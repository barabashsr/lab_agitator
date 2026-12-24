idf_component_register(
    SRCS "main.cpp" "telemetry.cpp" "pairing.cpp" "temperature.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_gptimer esp_driver_i2c nvs_flash esp_timer
             esp_wifi esp_netif esp_event esp_partition mqtt wifi_provisioning bt mbedtls)
if(AGITATOR_DEVKIT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AGITATOR_DEVKIT)
endif()
