#include "temperature.hpp"
#include "config.hpp"
#include "onewire_bus.h"
#include "ds18b20.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

void temperatureTask(void *queue) {
    onewire_bus_config_t config{};
    config.bus_gpio_num=cfg::oneWire;
    config.flags.en_pull_up=true; // idle bias when the probe harness is absent
    onewire_bus_rmt_config_t rmt{};
    rmt.max_rx_bytes=10;
    onewire_bus_handle_t bus=nullptr;
    ds18b20_config_t sensorConfig{};
    ds18b20_device_handle_t sensor=nullptr;
    if(onewire_new_bus_rmt(&config,&rmt,&bus)!=ESP_OK ||
       ds18b20_new_device_from_bus(bus,&sensorConfig,&sensor)!=ESP_OK) {
        if(bus) onewire_bus_del(bus);
        ESP_LOGE("agitator","Temperature interface unavailable");
        vTaskDelete(nullptr);
        return;
    }

    for(;;) {
        TickType_t start=xTaskGetTickCount();
        Temperature sample;
        float celsius;
        // Check presence quietly when the optional probe is absent. The driver
        // waits for conversion in this task only and validates the scratchpad CRC.
        if(onewire_bus_reset(bus)==ESP_OK &&
           ds18b20_trigger_temperature_conversion(sensor)==ESP_OK &&
           ds18b20_get_temperature(sensor,&celsius)==ESP_OK) {
            sample=Temperature::fromCelsius(celsius,esp_timer_get_time()/1000);
        }
        xQueueOverwrite(static_cast<QueueHandle_t>(queue),&sample);
        xTaskDelayUntil(&start,pdMS_TO_TICKS(1000));
    }
}
