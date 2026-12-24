#include "telemetry.hpp"
#include "heartbeat.hpp"
#include "pairing.hpp"
#include "direct.hpp"
#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "mbedtls/platform_util.h"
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
constexpr EventBits_t scanReady=BIT4, scanError=BIT5;
QueueHandle_t samples, commands, approvals;
std::atomic<uint32_t> paired{0};
Heartbeat heartbeat;
std::atomic<uint32_t> wifiDrops{0},connections{0};
std::atomic<bool> expectReceipt{false};
uint32_t numeric(const char *digits) {
    uint32_t n=1;
    for(int i=0;i<3;++i) {
        if(digits[i]<'0' || digits[i]>'9') return 0;
        n=n*10+digits[i]-'0';
    }
    return n;
}
struct Approval {int64_t created; char payload[16];};
EventGroupHandle_t events;
std::atomic<const char *> link{"off"};
struct Config {
    char id[33],host[128],ntp[128];
    struct Identity {char ca[4096],cert[4096],key[4096];};
    Identity *pem=nullptr;
    setup::Network saved;
    bool web=false, bluetooth=false;
    uint8_t setupKey[32];
    char token[80];
    uint64_t boot=0;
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
    c.web=read("token",c.token);
    bool valid=read("id",c.id) && c.topics.init(c.id) && read("host",c.host) &&
               read("ntp",c.ntp) && nvs_get_u16(nvs,"port",&c.port)==ESP_OK && c.port;
    if(c.web) {
        size_t size=sizeof c.setupKey;
        c.bluetooth=nvs_get_blob(nvs,"setup",c.setupKey,&size)==ESP_OK && size==sizeof c.setupKey;
        valid=valid && strlen(c.token)==64;
    } else {
        c.pem=new(std::nothrow) Config::Identity{};
        valid=valid && c.pem && read("ssid",c.saved.ssid) && read("pass",c.saved.password) &&
              c.saved.valid() && read("ca",c.pem->ca) && read("cert",c.pem->cert) && read("key",c.pem->key);
    }
    nvs_close(nvs);
    return valid;
}

std::atomic<int> disconnectReason{0};
void wifiEvent(void*,esp_event_base_t base,int32_t id,void *data) {
    if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(events,ipReady);
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_SCAN_DONE) {
        const auto *done=static_cast<wifi_event_sta_scan_done_t*>(data);
        xEventGroupSetBits(events,done->status?scanError:scanReady);
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
        auto reason=static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
        disconnectReason=reason;
        ++wifiDrops;
        ESP_LOGI(tag,"Wi-Fi disconnected, reason %u",unsigned(reason));
        xEventGroupClearBits(events,ipReady|brokerReady);
        xEventGroupSetBits(events,retry);
    }
}
void mqttEvent(void *arg,esp_event_base_t,int32_t id,void *data) {
    auto event=static_cast<esp_mqtt_event_handle_t>(data);
    auto &c=*static_cast<Config*>(arg);
    if(id==MQTT_EVENT_CONNECTED) {
        ++connections;
        heartbeat.reset(uint32_t(esp_timer_get_time()/1000));
        if(c.web) esp_mqtt_client_subscribe(event->client,c.topics.command,0);
        esp_mqtt_client_publish(event->client,c.topics.availability,"online",0,1,1);
        xEventGroupSetBits(events,brokerReady);
    } else if(id==MQTT_EVENT_DISCONNECTED) {
        xEventGroupClearBits(events,brokerReady);
        heartbeat.reset(uint32_t(esp_timer_get_time()/1000));
        if(commands) xQueueReset(commands);
        if(approvals) xQueueReset(approvals);
    } else if(id==MQTT_EVENT_DATA && c.web && !event->retain && !event->dup &&
              event->qos==0 && !event->current_data_offset &&
              event->data_len==event->total_data_len && event->topic &&
              size_t(event->topic_len)==strlen(c.topics.command) &&
              !memcmp(event->topic,c.topics.command,event->topic_len)) {
        if(event->data_len>=5 && !memcmp(event->data,"seen ",5)) {
            heartbeat.receive(event->data,event->data_len,c.boot,esp_timer_get_time()/1000);
            return;
        }
        if(event->data_len==10 && !memcmp(event->data,"paired ",7)) {
            paired=numeric(event->data+7);
            return;
        }
        Command command;
        if(decode(event->data,event->data_len,c.boot,command,true)) xQueueSend(commands,&command,0);
    }
}
void restoreNetwork(setup::Network &saved) {
    nvs_handle_t nvs;
    if(nvs_open("agitator",NVS_READONLY,&nvs)!=ESP_OK) return;
    size_t size=sizeof saved;
    uint8_t legacy=0;
    if(nvs_get_blob(nvs,"station",&saved,&size)!=ESP_OK || size!=sizeof saved || !saved.valid()) {
        saved={};
        // Migrate only a network enrolled by the previous ESP provisioning flow.
        if(nvs_get_u8(nvs,"wifi_paired",&legacy)==ESP_OK && legacy==1) {
            wifi_config_t prior{};
            if(esp_wifi_get_config(WIFI_IF_STA,&prior)==ESP_OK) {
                memcpy(saved.ssid,prior.sta.ssid,sizeof prior.sta.ssid);
                memcpy(saved.password,prior.sta.password,sizeof prior.sta.password);
                if(!saved.valid()) saved={};
            }
        }
    }
    nvs_close(nvs);
}
bool saveNetwork(const setup::Network &candidate) {
    nvs_handle_t nvs;
    if(nvs_open("agitator",NVS_READWRITE,&nvs)!=ESP_OK) return false;
    bool ok=nvs_set_blob(nvs,"station",&candidate,sizeof candidate)==ESP_OK && nvs_commit(nvs)==ESP_OK;
    nvs_close(nvs);
    return ok;
}
esp_err_t configure(const setup::Network &network) {
    wifi_config_t wifi{};
    memcpy(wifi.sta.ssid,network.ssid,sizeof wifi.sta.ssid);
    memcpy(wifi.sta.password,network.password,sizeof wifi.sta.password);
    wifi.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    auto result=esp_wifi_set_config(WIFI_IF_STA,&wifi);
    mbedtls_platform_zeroize(&wifi,sizeof wifi);
    return result;
}
esp_err_t initWifi(Config &c) {
    ESP_RETURN_ON_ERROR(esp_netif_init(),tag,"netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(),tag,"event loop");
    if(!esp_netif_create_default_wifi_sta()) return ESP_ERR_NO_MEM;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    // Suppress driver info logs containing SSIDs. Report numeric reasons above.
    esp_log_level_set("wifi",ESP_LOG_WARN);
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init),tag,"Wi-Fi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA),tag,"Wi-Fi station mode");
    if(c.web) restoreNetwork(c.saved);
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM),tag,"Wi-Fi storage");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,
                         wifiEvent,nullptr),tag,"disconnect handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_SCAN_DONE,
                         wifiEvent,nullptr),tag,"scan handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,
                         wifiEvent,nullptr),tag,"IP handler");
    ESP_RETURN_ON_ERROR(configure(c.saved),tag,"Wi-Fi config");
    ESP_RETURN_ON_ERROR(esp_wifi_start(),tag,"Wi-Fi start");
    // Reduce peak TX load after observed USB brownouts. Keep CPU and radio awake.
    if(c.web) ESP_RETURN_ON_ERROR(esp_wifi_set_max_tx_power(56),tag,"Wi-Fi TX limit");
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
    options.credentials.client_id=c.id;
    if(c.web) {
        options.broker.address.transport=MQTT_TRANSPORT_OVER_WSS;
        options.broker.address.path="/agitator/mqtt";
        options.broker.verification.crt_bundle_attach=esp_crt_bundle_attach;
        options.credentials.username=c.id;
        options.credentials.authentication.password=c.token;
    } else {
        options.broker.address.transport=MQTT_TRANSPORT_OVER_SSL;
        options.broker.verification.certificate=c.pem->ca;
        options.credentials.authentication.certificate=c.pem->cert;
        options.credentials.authentication.key=c.pem->key;
    }
    options.session.last_will={c.topics.availability,"offline",0,1,1};
    options.session.keepalive=15;
    options.network.reconnect_timeout_ms=5000;
    options.network.timeout_ms=10000;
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

bool startScan() {
    // A synchronous scan can outlast the four-second heartbeat window.
    xEventGroupClearBits(events,scanReady|scanError);
    wifi_scan_config_t cfg{};
    cfg.scan_type=WIFI_SCAN_TYPE_ACTIVE;
    cfg.scan_time.active.min=60;
    cfg.scan_time.active.max=120;
    auto err=esp_wifi_scan_start(&cfg,false);
    if(err!=ESP_OK) {
        ESP_LOGW(tag,"Scan unavailable: %s",esp_err_to_name(err));
        setup::result(setup::ScanFailed);
        return false;
    }
    return true;
}
void finishScan() {
    setup::Networks list;
    wifi_ap_record_t ap{};
    while(list.bytes[0]<setup::Networks::limit && esp_wifi_scan_get_ap_record(&ap)==ESP_OK) {
        if(ap.authmode==WIFI_AUTH_WPA2_PSK || ap.authmode==WIFI_AUTH_WPA_WPA2_PSK ||
           ap.authmode==WIFI_AUTH_WPA2_WPA3_PSK || ap.authmode==WIFI_AUTH_WPA3_PSK)
            list.add(ap.ssid,ap.rssi);
    }
    esp_wifi_clear_ap_list();
    ESP_LOGI(tag,"Wi-Fi scan complete, %u networks",unsigned(list.bytes[0]));
    setup::scanned(list);
}
setup::Status joinFailure(int reason) {
    switch(reason) {
        case WIFI_REASON_NO_AP_FOUND: return setup::NotFound;
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD: return setup::Incompatible;
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT: return setup::AuthFailed;
        default: return setup::Failed;
    }
}
void changeNetwork(Config &c,const setup::Network &candidate) {
    // Test in volatile station storage. Never discard the previous network on a bad password.
    link="joining";
    esp_wifi_disconnect();
    xEventGroupClearBits(events,ipReady|retry|brokerReady);
    disconnectReason=0;
    bool joined=false;
    if(configure(candidate)==ESP_OK && esp_wifi_connect()==ESP_OK) {
        // A delayed disconnect event from the previous network may set retry.
        // Only a new DHCP lease on the requested SSID qualifies for saving.
        auto bits=xEventGroupWaitBits(events,ipReady,pdFALSE,pdFALSE,pdMS_TO_TICKS(20000));
        wifi_ap_record_t ap{};
        joined=(bits&ipReady) && esp_wifi_sta_get_ap_info(&ap)==ESP_OK &&
               !strncmp(reinterpret_cast<char*>(ap.ssid),candidate.ssid,sizeof candidate.ssid);
    }
    if(joined && saveNetwork(candidate)) {
        c.saved=candidate;
        setup::result(setup::Saved);
        return;
    }
    auto failure=joinFailure(disconnectReason.load());
    esp_wifi_disconnect();
    xEventGroupClearBits(events,ipReady|brokerReady);
    if(configure(c.saved)==ESP_OK && c.saved.valid()) xEventGroupSetBits(events,retry);
    setup::result(joined?setup::Storage:failure);
}
void run(Config &c) {
    expectReceipt=c.web;
    Radio radio;
    radio.reset=int(esp_reset_reason());
    ESP_LOGI(tag,"Boot reset reason %d",radio.reset);
    if(initWifi(c)!=ESP_OK) return;
    esp_fill_random(&c.boot,sizeof(c.boot));
    uint32_t sequence=0;
    esp_mqtt_client_handle_t mqtt=nullptr;
    int64_t nextWifi=0;
    bool startedTime=false;
    if(c.saved.valid() && esp_wifi_connect()!=ESP_OK) xEventGroupSetBits(events,retry);
    // Let station association start before bringing up the second radio.
    // Bound the delay so a missing router cannot block Bluetooth setup.
    if(c.bluetooth && c.saved.valid()) {
        xEventGroupWaitBits(events,ipReady,pdFALSE,pdFALSE,pdMS_TO_TICKS(3500));
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    if(c.bluetooth && !setup::start(c.setupKey)) ESP_LOGE(tag,"Bluetooth setup unavailable");
    bool stopped=false;
    int64_t nextRadio=0,scanUntil=0;
    for(;;) {
        Sample sample;
        bool fresh=xQueueReceive(samples,&sample,pdMS_TO_TICKS(500))==pdTRUE;
        int64_t now=esp_timer_get_time()/1000;
        if(fresh) stopped=sample.state==Stopped;
        if(scanUntil) {
            const auto flags=xEventGroupGetBits(events);
            if((flags&scanError) || now>=scanUntil) {
                esp_wifi_scan_stop();
                esp_wifi_clear_ap_list();
                setup::result(setup::ScanFailed);
                scanUntil=0;
            } else if(flags&scanReady) {
                finishScan();
                scanUntil=0;
            }
        }
        setup::Network candidate;
        if(!scanUntil && setup::take(candidate)) {
            if(!stopped) setup::result(setup::Busy);
            else if(!candidate.ssid[0]) {
                if(startScan()) scanUntil=now+10000;
            }
            else {
                if(mqtt) {
                    esp_mqtt_client_stop(mqtt);
                    esp_mqtt_client_destroy(mqtt);
                    mqtt=nullptr;
                }
                xEventGroupClearBits(events,brokerReady);
                xQueueReset(commands);
                changeNetwork(c,candidate);
                startedTime=false;
                nextWifi=0;
                mbedtls_platform_zeroize(&candidate,sizeof candidate);
                continue;
            }
            mbedtls_platform_zeroize(&candidate,sizeof candidate);
        }
        if(!c.saved.valid()) {link="pair";continue;}
        if(c.web && now>=nextRadio) {
            if(esp_wifi_sta_get_rssi(&radio.dbm)!=ESP_OK) radio.dbm=0;
            ESP_LOGI(tag,"Radio rssi=%d dBm wifi_drops=%" PRIu32 " reason=%d mqtt_connections=%" PRIu32
                     " sent=%" PRIu32 " confirmed=%" PRIu32 " publish_errors=%" PRIu32,
                     radio.dbm,wifiDrops.load(),disconnectReason.load(),connections.load(),
                     sequence,heartbeat.confirmed.load(),radio.failed);
            nextRadio=now+5000;
        }
        auto bits=xEventGroupGetBits(events);
        if(!(bits&ipReady)) {
            link="wifi";
            startedTime=false;
            if(!scanUntil && (bits&retry) && now>=nextWifi) {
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
        if(c.web && heartbeat.stalled(uint32_t(now))) {
            ESP_LOGW(tag,"No fresh server receipt in 12 s, reconnecting MQTT");
            heartbeat.reset(uint32_t(now));
            esp_mqtt_client_disconnect(mqtt);
            continue;
        }
        Approval code;
        if(approvals && xQueueReceive(approvals,&code,0)==pdTRUE && now-code.created<2500)
            esp_mqtt_client_publish(mqtt,c.topics.pair,code.payload,0,0,0);
        if(!fresh || now-sample.uptime>1500) continue;
        timeval tv;
        gettimeofday(&tv,nullptr);
        int64_t unixMs=int64_t(tv.tv_sec)*1000+tv.tv_usec/1000-(now-sample.uptime);
        char payload[1024];
        if(!c.web) sample.panel.revision=0;
        radio.reason=disconnectReason.load();
        radio.wifiDrops=wifiDrops.load();
        radio.connections=connections.load();
        radio.confirmed=heartbeat.confirmed.load();
        if(encode(payload,sizeof(payload),sample,c.id,c.boot,++sequence,unixMs,c.web?&radio:nullptr)) {
            // Live snapshots only. No queue of stale history on reconnect.
            heartbeat.sent=sequence;
            if(esp_mqtt_client_publish(mqtt,c.topics.state,payload,0,0,0)<0) ++radio.failed;
        }
    }
}
void worker(void *arg) {
    run(*static_cast<Config*>(arg));
    if(strcmp(link.load(),"pair")) {
        link="fault";
        ESP_LOGE(tag,"Telemetry stopped. Local controls remain available.");
    }
    vTaskDelete(nullptr);
}
}

void start() {
    static Config config{};
    link="fault";
    if(!load(config)) return;
    if(config.bluetooth && !direct::init()) return;
    if(config.web && (!(commands=xQueueCreate(2,sizeof(Command))) ||
                      !(approvals=xQueueCreate(1,sizeof(Approval))))) return;
    samples=xQueueCreate(1,sizeof(Sample));
    events=xEventGroupCreate();
    if(!samples || !events) return;
    link="wifi";
    if(xTaskCreate(worker,"telemetry",8192,&config,1,nullptr)!=pdPASS) link="fault";
}
bool take(Command &command) {
    return commands && events && (xEventGroupGetBits(events)&brokerReady) &&
           xQueueReceive(commands,&command,0)==pdTRUE;
}
bool claimed(const char *digits) {
    return paired.exchange(0)==numeric(digits);
}
bool submitCode(const char *digits,int64_t now,uint32_t request) {
    paired=0;
    if(!approvals || !events || !(xEventGroupGetBits(events)&brokerReady)) return false;
    Approval a{now,{}};
    if(request) snprintf(a.payload,sizeof a.payload,"%" PRIu32 " %.3s",request,digits);
    else memcpy(a.payload,digits,3);
    return xQueueOverwrite(approvals,&a)==pdTRUE;
}
void offer(const Sample &sample) {
    if(samples) xQueueOverwrite(samples,&sample);
}
const char *status() {
    const char *value=link.load();
    if(expectReceipt.load() && !strcmp(value,"online") &&
       !heartbeat.live(uint32_t(esp_timer_get_time()/1000))) return "stale";
    return value;
}
}
