#include "pairing.hpp"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "freertos/event_groups.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_ble.h"

namespace {
EventGroupHandle_t events;
void event(void*,esp_event_base_t,int32_t id,void*) {
    if(id==WIFI_PROV_CRED_SUCCESS) xEventGroupSetBits(events,BIT0);
    if(id==WIFI_PROV_CRED_FAIL) xEventGroupSetBits(events,BIT1);
    if(id==WIFI_PROV_END) xEventGroupSetBits(events,BIT2);
}
}
[[noreturn]] void pairWifi(QueueHandle_t frames) {
    events=xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    if(!esp_netif_create_default_wifi_sta()) esp_restart();
    wifi_init_config_t wifi=WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA,mac));
    char name[16],pop[10];
    snprintf(name,sizeof name,"PROV_%02X%02X%02X",mac[3],mac[4],mac[5]);
    snprintf(pop,sizeof pop,"%08u",unsigned(esp_random()%90000000+10000000));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_PROV_EVENT,ESP_EVENT_ANY_ID,event,nullptr));
    wifi_prov_mgr_config_t config{};
    config.scheme=wifi_prov_scheme_ble;
    config.scheme_event_handler=WIFI_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM;
    ESP_ERROR_CHECK(wifi_prov_mgr_init(config));
    uint8_t uuid[]={0xb4,0xdf,0x5a,0x1c,0x3f,0x6b,0xf4,0xbf,0xea,0x4a,0x82,0x03,0x04,0x90,0x1a,0x02};
    ESP_ERROR_CHECK(wifi_prov_scheme_ble_set_service_uuid(uuid));
    ESP_ERROR_CHECK(wifi_prov_mgr_start_provisioning(WIFI_PROV_SECURITY_1,pop,name,nullptr));
    static Frame frame;
    auto show=[&](const char *status) {
        frame={};
        frame.centered("BLE WIFI SETUP",64,1);
        frame.centered(name,64,15);
        frame.text(pop,17,29,2);
        frame.centered(status,64,53);
        xQueueOverwrite(frames,&frame);
    };
    show("ESP BLE PROV");
    auto bits=xEventGroupWaitBits(events,BIT0|BIT1|BIT2,pdFALSE,pdFALSE,pdMS_TO_TICKS(180000));
    if(bits&BIT0) {
        nvs_handle_t setup;
        ESP_ERROR_CHECK(nvs_open("agitator",NVS_READWRITE,&setup));
        ESP_ERROR_CHECK(nvs_set_u8(setup,"wifi_paired",1));
        ESP_ERROR_CHECK(nvs_commit(setup));
        nvs_close(setup);
        show("WIFI OK");
        xEventGroupWaitBits(events,BIT2,pdFALSE,pdFALSE,pdMS_TO_TICKS(30000));
        // Let the phone read success before restarting without the BLE stack.
        vTaskDelay(pdMS_TO_TICKS(1200));
    } else {
        show(bits&BIT1?"WIFI FAILED":"TIMEOUT");
        vTaskDelay(pdMS_TO_TICKS(2500));
    }
    esp_restart();
}
