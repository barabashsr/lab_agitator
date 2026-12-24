#include "pairing.hpp"
#include <atomic>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mbedtls/gcm.h"
#include "mbedtls/platform_util.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

namespace setup {
namespace {
constexpr char tag[]="setup", name[]="Agitator 01";
// Browser UUIDs are 9c7d1300/1-c1d4-4247-a391-f34b1b263fa2.
ble_uuid128_t service=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x00,0x13,0x7d,0x9c);
ble_uuid128_t channel=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x01,0x13,0x7d,0x9c);
QueueHandle_t incoming;
std::atomic<Status> state{Ready};
const uint8_t *secret;
uint8_t challenge[12], addressType;
Packet frame;
bool started=false;
int64_t elapsed() {return esp_timer_get_time()/1000;}

void accept() {
    // Web Crypto sends IV | ciphertext | tag. The per-connection challenge
    // is authenticated as additional data and is consumed on each attempt.
    uint8_t plain[96]{};
    size_t length=frame.size-28;
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    bool ok=mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,secret,256)==0 &&
        mbedtls_gcm_auth_decrypt(&gcm,length,frame.bytes,12,challenge,sizeof challenge,
            frame.bytes+12+length,16,frame.bytes+12,plain)==0;
    mbedtls_gcm_free(&gcm);
    esp_fill_random(challenge,sizeof challenge);
    Network candidate;
    if(ok && candidate.unpack(plain,length) && open(elapsed())) {
        state=Joining;
        if(xQueueSend(incoming,&candidate,0)!=pdTRUE) state=Busy;
    } else state=Invalid;
    mbedtls_platform_zeroize(plain,sizeof plain);
    mbedtls_platform_zeroize(&candidate,sizeof candidate);
    frame.reset();
}
int access(uint16_t,uint16_t,ble_gatt_access_ctxt *ctx,void*) {
    if(!open(elapsed())) return BLE_ATT_ERR_UNLIKELY;
    if(ctx->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        uint8_t response[13]={uint8_t(state.load())};
        memcpy(response+1,challenge,12);
        return os_mbuf_append(ctx->om,response,sizeof response)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if(ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR || state==Joining) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    uint8_t bytes[20];
    uint16_t length=0;
    if(ble_hs_mbuf_to_flat(ctx->om,bytes,sizeof bytes,&length)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    auto part=frame.append(bytes,length);
    if(part==Packet::Error) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(part==Packet::Complete) accept();
    return 0;
}
int event(ble_gap_event*,void*);
void advertise() {
    int64_t remaining=windowMs-elapsed();
    if(remaining<=0) return;
    ble_hs_adv_fields fields{};
    fields.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128=&service;
    fields.num_uuids128=1; fields.uuids128_is_complete=1;
    ble_hs_adv_fields scan{};
    scan.name=(const uint8_t*)name; scan.name_len=sizeof(name)-1; scan.name_is_complete=1;
    ble_gap_adv_params params{};
    params.conn_mode=BLE_GAP_CONN_MODE_UND;
    params.disc_mode=BLE_GAP_DISC_MODE_GEN;
    if(ble_gap_adv_set_fields(&fields) || ble_gap_adv_rsp_set_fields(&scan) ||
       ble_gap_adv_start(addressType,nullptr,int32_t(remaining),&params,event,nullptr))
        ESP_LOGE(tag,"BLE advertising failed");
    else ESP_LOGI(tag,"BLE Wi-Fi setup available for %d s",int(remaining/1000));
}
int event(ble_gap_event *e,void*) {
    if(e->type==BLE_GAP_EVENT_CONNECT && !e->connect.status) {
        frame.reset();
        esp_fill_random(challenge,sizeof challenge);
    } else if(e->type==BLE_GAP_EVENT_DISCONNECT || e->type==BLE_GAP_EVENT_CONNECT) {
        frame.reset();
        advertise();
    }
    return 0;
}
void syncHost() {
    if(!ble_hs_util_ensure_addr(0) && !ble_hs_id_infer_auto(0,&addressType)) advertise();
}
void host(void*) { nimble_port_run(); nimble_port_freertos_deinit(); }
}
bool start(const uint8_t *key) {
    incoming=xQueueCreate(1,sizeof(Network));
    if(!incoming || nimble_port_init()!=ESP_OK) return false;
    secret=key;
    ble_svc_gap_init(); ble_svc_gatt_init();
    static ble_gatt_chr_def chars[2]{};
    chars[0].uuid=&channel.u;
    chars[0].access_cb=access;
    chars[0].flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE;
    static ble_gatt_svc_def services[2]{};
    services[0].type=BLE_GATT_SVC_TYPE_PRIMARY;
    services[0].uuid=&service.u;
    services[0].characteristics=chars;
    if(ble_svc_gap_device_name_set(name) || ble_gatts_count_cfg(services) ||
       ble_gatts_add_svcs(services)) {nimble_port_deinit();return false;}
    ble_hs_cfg.sync_cb=syncHost;
    nimble_port_freertos_init(host);
    started=true;
    return true;
}
bool take(Network &c) {return incoming && xQueueReceive(incoming,&c,0)==pdTRUE;}
void result(Status status) {state=status;}
void expire(int64_t uptime) {
    if(started && !open(uptime)) {
        started=false;
        if(!nimble_port_stop() && nimble_port_deinit()==ESP_OK) ESP_LOGI(tag,"BLE setup closed");
        else ESP_LOGW(tag,"BLE shutdown incomplete, setup disabled");
    }
}
}
