#include "telemetry.hpp"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include <atomic>
#include <cstring>
#include <sys/time.h>

#if !CONFIG_PARTITION_TABLE_CUSTOM
#error "Use partitions.csv to keep labnet separate from agitator presets"
#endif
#if !CONFIG_MBEDTLS_HAVE_TIME_DATE
#error "Enable CONFIG_MBEDTLS_HAVE_TIME_DATE for broker certificate validity checks"
#endif

namespace lab {
namespace {
constexpr auto tag="labnet";
constexpr EventBits_t retry=BIT0, ipReady=BIT1, clockReady=BIT2, brokerReady=BIT3;
QueueHandle_t samples;
EventGroupHandle_t events;
std::atomic<const char *> link{"off"};
struct Config {
    char id[33],host[128],ntp[128],ssid[33],pass[64];
    char ca[4096],cert[4096],key[4096];
    uint16_t port;
    Topics topics;
};

bool load(Config &c) {
    auto part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,tag);
    uint32_t first;
    if(!part || esp_partition_read(part,0,&first,sizeof(first))!=ESP_OK) return false;
    if(first==UINT32_MAX) { link="unconfigured"; return false; }
    if(nvs_flash_init_partition(tag)!=ESP_OK) return false;
    nvs_handle_t nvs;
    if(nvs_open_from_partition(tag,tag,NVS_READONLY,&nvs)!=ESP_OK) return false;
    auto read=[&](const char *key,auto &dest) {
        size_t size=sizeof(dest);
        return nvs_get_str(nvs,key,dest,&size)==ESP_OK && size>1;
    };
    bool valid=read("id",c.id) && c.topics.init(c.id) && read("host",c.host) &&
               read("ntp",c.ntp) && read("ssid",c.ssid) && read("pass",c.pass) &&
               strlen(c.pass)>=8 && read("ca",c.ca) && read("cert",c.cert) &&
               read("key",c.key) && nvs_get_u16(nvs,"port",&c.port)==ESP_OK && c.port;
    nvs_close(nvs);
    return valid;
}

void wifiEvent(void*,esp_event_base_t base,int32_t id,void*) {
    if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(events,ipReady);
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events,ipReady|brokerReady);
        xEventGroupSetBits(events,retry);
    }
}
void mqttEvent(void *arg,esp_event_base_t,int32_t id,void *data) {
    if(id==MQTT_EVENT_CONNECTED) {
        auto event=static_cast<esp_mqtt_event_handle_t>(data);
        auto &c=*static_cast<Config*>(arg);
        esp_mqtt_client_publish(event->client,c.topics.availability,"online",0,1,1);
        xEventGroupSetBits(events,brokerReady);
    } else if(id==MQTT_EVENT_DISCONNECTED) {
        xEventGroupClearBits(events,brokerReady);
    }
}
esp_err_t initWifi(const Config &c) {
    ESP_RETURN_ON_ERROR(esp_netif_init(),tag,"netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(),tag,"event loop");
    if(!esp_netif_create_default_wifi_sta()) return ESP_ERR_NO_MEM;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init),tag,"Wi-Fi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM),tag,"Wi-Fi storage");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,
                         wifiEvent,nullptr),tag,"disconnect handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,
                         wifiEvent,nullptr),tag,"IP handler");
    wifi_config_t wifi{};
    memcpy(wifi.sta.ssid,c.ssid,strlen(c.ssid));
    memcpy(wifi.sta.password,c.pass,strlen(c.pass));
    wifi.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA),tag,"Wi-Fi station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA,&wifi),tag,"Wi-Fi config");
    ESP_RETURN_ON_ERROR(esp_wifi_start(),tag,"Wi-Fi start");
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE),tag,"Wi-Fi power mode");
    esp_sntp_config_t timeConfig=ESP_NETIF_SNTP_DEFAULT_CONFIG(c.ntp);
    timeConfig.start=false;
    timeConfig.wait_for_sync=false;
    timeConfig.sync_cb=[](timeval*){ xEventGroupSetBits(events,clockReady); };
    return esp_netif_sntp_init(&timeConfig);
}
esp_mqtt_client_handle_t connectBroker(Config &c) {
    esp_mqtt_client_config_t options{};
    options.broker.address.hostname=c.host;
    options.broker.address.port=c.port;
    options.broker.address.transport=MQTT_TRANSPORT_OVER_SSL;
    options.broker.verification.certificate=c.ca;
    options.credentials.client_id=c.id;
    options.credentials.authentication.certificate=c.cert;
    options.credentials.authentication.key=c.key;
    options.session.last_will={c.topics.availability,"offline",0,1,1};
    options.session.keepalive=15;
    options.network.reconnect_timeout_ms=5000;
    options.network.timeout_ms=5000;
    options.task.priority=2;
    options.outbox.limit=4096;
    auto mqtt=esp_mqtt_client_init(&options);
    if(!mqtt) return nullptr;
    if(esp_mqtt_client_register_event(mqtt,MQTT_EVENT_ANY,mqttEvent,&c)!=ESP_OK ||
       esp_mqtt_client_start(mqtt)!=ESP_OK) {
        esp_mqtt_client_destroy(mqtt);
        return nullptr;
    }
    return mqtt;
}

void run(Config &c) {
    if(initWifi(c)!=ESP_OK) return;
    uint64_t boot;
    esp_fill_random(&boot,sizeof(boot));
    uint32_t sequence=0;
    esp_mqtt_client_handle_t mqtt=nullptr;
    int64_t nextWifi=0;
    bool startedTime=false;
    xEventGroupSetBits(events,retry);
    for(;;) {
        Sample sample;
        bool fresh=xQueueReceive(samples,&sample,pdMS_TO_TICKS(500))==pdTRUE;
        auto bits=xEventGroupGetBits(events);
        int64_t now=esp_timer_get_time()/1000;
        if(!(bits&ipReady)) {
            link="wifi";
            startedTime=false;
            if((bits&retry) && now>=nextWifi) {
                xEventGroupClearBits(events,retry);
                if(esp_wifi_connect()!=ESP_OK) xEventGroupSetBits(events,retry);
                nextWifi=now+5000;
            }
            continue;
        }
        if(!(bits&clockReady)) {
            link="clock";
            if(!startedTime) startedTime=esp_netif_sntp_start()==ESP_OK;
            continue;
        }
        if(!mqtt) {
            mqtt=connectBroker(c);
            if(!mqtt) return;
        }
        if(!(bits&brokerReady)) { link="broker"; continue; }
        link="online";
        if(!fresh || now-sample.uptime>1500) continue;
        timeval tv;
        gettimeofday(&tv,nullptr);
        int64_t unixMs=int64_t(tv.tv_sec)*1000+tv.tv_usec/1000-(now-sample.uptime);
        char payload[512];
        if(encode(payload,sizeof(payload),sample,c.id,boot,++sequence,unixMs)) {
            // Live snapshots only. No queue of stale history on reconnect.
            esp_mqtt_client_publish(mqtt,c.topics.state,payload,0,0,0);
        }
    }
}
void worker(void *arg) {
    run(*static_cast<Config*>(arg));
    link="fault";
    ESP_LOGE(tag,"Telemetry stopped. Local controls remain available.");
    vTaskDelete(nullptr);
}
}

void start() {
    static Config config{};
    link="fault";
    if(!load(config)) return;
    samples=xQueueCreate(1,sizeof(Sample));
    events=xEventGroupCreate();
    if(!samples || !events) return;
    link="wifi";
    if(xTaskCreate(worker,"telemetry",6144,&config,1,nullptr)!=pdPASS) link="fault";
}
void offer(const Sample &sample) {
    if(samples) xQueueOverwrite(samples,&sample);
}
const char *status() { return link.load(); }
}
