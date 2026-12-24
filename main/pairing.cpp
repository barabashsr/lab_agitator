#include "pairing.hpp"
#include "direct.hpp"
#include <atomic>
#include "esp_log.h"
#include "esp_bt.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mbedtls/gcm.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

namespace direct {
namespace {QueueHandle_t samples,commands;}
bool init() {
    samples=xQueueCreate(1,sizeof(lab::Sample));
    commands=xQueueCreate(2,sizeof(lab::Command));
    return samples && commands;
}
void offer(const lab::Sample &s) {if(samples) xQueueOverwrite(samples,&s);}
bool take(lab::Command &cmd) {return commands && xQueueReceive(commands,&cmd,0)==pdTRUE;}
}

namespace setup {
namespace {
constexpr char tag[]="setup", name[]="Agitator 01";
// Browser UUIDs are 9c7d1300/1/2-c1d4-4247-a391-f34b1b263fa2.
ble_uuid128_t service=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x00,0x13,0x7d,0x9c);
ble_uuid128_t channel=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x01,0x13,0x7d,0x9c);
ble_uuid128_t pairing=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x02,0x13,0x7d,0x9c);
struct Answer {uint32_t ticket; char digits[3];};
QueueHandle_t replies;
std::atomic<uint32_t> current{0}, pending{0};
uint32_t counter=0;
// A fresh proof consumes an attempt even if the browser never replies.
// Limit unattended guesses across reconnects, without limiting paired sessions.
int64_t proofsAt[3]={};
unsigned proofIndex=0;
uint8_t nonce[16]{},proof[17]{};
QueueHandle_t incoming;
std::atomic<Status> state{Ready};
const uint8_t *secret;
uint8_t challenge[12], addressType;
Packet frame;
// The BLE host queues an authenticated request. The network task writes the
// encrypted response before publishing ScanReady via the atomic status.
uint8_t scanChallenge[12],scanData[28+sizeof(Networks::bytes)];
size_t scanSize=0;
int selectedPart=-1;
constexpr int partSize=18;
int64_t elapsed() {return esp_timer_get_time()/1000;}

bool mac(const uint8_t *input,size_t length,uint8_t *out) {
    return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                           secret,32,input,length,out)==0;
}
// Connection-specific challenge is sent in the clear. Only a paired
// browser can obtain the corresponding key from the HTTPS service.
ble_uuid128_t linkUUID=BLE_UUID128_INIT(0xa2,0x3f,0x26,0x1b,0x4b,0xf3,0x91,0xa3,0x47,0x42,0xd4,0xc1,0x03,0x13,0x7d,0x9c);
uint8_t linkKey[32],reply[448];
uint64_t linkBoot;
uint32_t sequence=0;
size_t replySize=0;
Packet request;
bool linkReady=false;
void openLink() {
    request.reset();
    uint8_t input[20]={'C','T','R','L'};
    esp_fill_random(input+4,16);
    linkReady=mac(input,sizeof input,linkKey);
    memcpy(reply,input+4,16);
    replySize=16;
    linkBoot=0;
    for(int i=0;i<8;++i) linkBoot=(linkBoot<<8)|reply[i];
}
int snapshot(const uint8_t *nonce) {
    lab::Sample s;
    if(xQueuePeek(direct::samples,&s,0)!=pdTRUE || elapsed()-s.uptime>2500) return BLE_ATT_ERR_UNLIKELY;
    char plain[400];
    int n=direct::encode(plain,sizeof plain,s,++sequence,connection(lab::status()));
    uint8_t aad[20]={'S','T','A','1'};
    memcpy(aad+4,nonce,16);
    esp_fill_random(reply,12);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    bool ok=n>0 && mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,linkKey,256)==0 &&
        mbedtls_gcm_crypt_and_tag(&gcm,MBEDTLS_GCM_ENCRYPT,n,reply,12,aad,sizeof aad,
            reinterpret_cast<uint8_t*>(plain),reply+12,16,reply+12+n)==0;
    mbedtls_gcm_free(&gcm);
    replySize=ok?n+28:0;
    return ok?0:BLE_ATT_ERR_UNLIKELY;
}
int controlCommand() {
    uint8_t plain[96]{};
    size_t n=request.size-28;
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    const uint8_t aad[]={'C','M','D','1'};
    bool ok=mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,linkKey,256)==0 &&
        mbedtls_gcm_auth_decrypt(&gcm,n,request.bytes,12,aad,sizeof aad,request.bytes+12+n,16,
                                request.bytes+12,plain)==0;
    mbedtls_gcm_free(&gcm);
    lab::Command cmd;
    if(!ok || !lab::decode(reinterpret_cast<char*>(plain),n,linkBoot,cmd) ||
       cmd.seq>sequence || xQueueSend(direct::commands,&cmd,0)!=pdTRUE)
        return BLE_ATT_ERR_UNLIKELY;
    return 0;
}
int linkAccess(uint16_t,uint16_t,ble_gatt_access_ctxt *ctx,void*) {
    if(!linkReady) return BLE_ATT_ERR_UNLIKELY;
    if(ctx->op==BLE_GATT_ACCESS_OP_READ_CHR)
        return os_mbuf_append(ctx->om,reply,replySize)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    if(ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    uint8_t bytes[20];
    uint16_t len=0;
    if(ble_hs_mbuf_to_flat(ctx->om,bytes,sizeof bytes,&len)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(len==17 && bytes[0]==0xfe) return snapshot(bytes+1);
    auto part=request.append(bytes,len);
    if(part==Packet::Error) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(part==Packet::More) return 0;
    int result=controlCommand();
    request.reset();
    return result;
}
int pairAccess(uint16_t,uint16_t,ble_gatt_access_ctxt *ctx,void*) {
    if(ctx->op==BLE_GATT_ACCESS_OP_WRITE_CHR) {
        if(proofsAt[proofIndex]>elapsed()) return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
        uint16_t length=0;
        if(ble_hs_mbuf_to_flat(ctx->om,nonce,sizeof nonce,&length) || length!=sizeof nonce)
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        memset(proof,0,sizeof proof);
        proof[0]=1;
        current=++counter;
        pending=counter;
        return 0;
    }
    if(ctx->op!=BLE_GATT_ACCESS_OP_READ_CHR) return BLE_ATT_ERR_READ_NOT_PERMITTED;
    Answer a{};
    if(xQueueReceive(replies,&a,0)==pdTRUE && a.ticket==current && proof[0]==1) {
        proof[0]=3;
        if(a.digits[0]) {
            uint8_t message[23]={'P','A','I','R'},digest[32];
            memcpy(message+4,nonce,16);
            memcpy(message+20,a.digits,3);
            if(mac(message,sizeof message,digest)) {
                proofsAt[proofIndex]=elapsed()+600000;
                proofIndex=(proofIndex+1)%3;
                proof[0]=2;
                memcpy(proof+1,digest,16);
            }
            mbedtls_platform_zeroize(digest,sizeof digest);
        }
    }
    if(os_mbuf_append(ctx->om,proof,sizeof proof)) return BLE_ATT_ERR_INSUFFICIENT_RES;
    // The browser reads the proof only after its user enters the OLED code.
    if(proof[0]!=1) {
        current=0;
        memset(proof,0,sizeof proof);
    }
    return 0;
}
void accept() {
    // Web Crypto sends IV | ciphertext | tag. The per-connection challenge
    // is authenticated as additional data and is consumed on each attempt.
    uint8_t plain[96]{};
    size_t length=frame.size-28;
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    uint8_t context[16]={'W','I','F','I'},key[32];
    memcpy(context+4,challenge,sizeof challenge);
    bool ok=mac(context,sizeof context,key) &&
        mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,key,256)==0 &&
        mbedtls_gcm_auth_decrypt(&gcm,length,frame.bytes,12,challenge,sizeof challenge,
            frame.bytes+12+length,16,frame.bytes+12,plain)==0;
    mbedtls_gcm_free(&gcm);
    mbedtls_platform_zeroize(key,sizeof key);
    bool scan=ok && length==sizeof scanRequest && !memcmp(plain,scanRequest,length);
    if(scan) memcpy(scanChallenge,challenge,sizeof challenge);
    esp_fill_random(challenge,sizeof challenge);
    Network candidate;
    if(ok && (scan || candidate.unpack(plain,length))) {
        state=scan?Scanning:Joining;
        if(xQueueSend(incoming,&candidate,0)!=pdTRUE) state=Busy;
    } else state=Invalid;
    mbedtls_platform_zeroize(plain,sizeof plain);
    mbedtls_platform_zeroize(&candidate,sizeof candidate);
    frame.reset();
}
int access(uint16_t,uint16_t,ble_gatt_access_ctxt *ctx,void*) {
    if(ctx->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        if(selectedPart>=0 && state==ScanReady) {
            uint8_t chunk[20]={0x40,uint8_t(selectedPart)};
            size_t offset=selectedPart*partSize;
            selectedPart=-1;
            if(offset>=scanSize) return BLE_ATT_ERR_INVALID_OFFSET;
            size_t n=scanSize-offset;
            if(n<=partSize) chunk[0]|=0x80;
            else n=partSize;
            memcpy(chunk+2,scanData+offset,n);
            return os_mbuf_append(ctx->om,chunk,n+2)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        uint8_t response[13]={uint8_t(state.load())};
        memcpy(response+1,challenge,12);
        return os_mbuf_append(ctx->om,response,sizeof response)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if(ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR || state==Joining || state==Scanning) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    uint8_t bytes[20];
    uint16_t length=0;
    if(ble_hs_mbuf_to_flat(ctx->om,bytes,sizeof bytes,&length)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    selectedPart=-1;
    if(length==2 && bytes[0]==0xff && state==ScanReady) {
        selectedPart=bytes[1];
        return 0;
    }
    auto part=frame.append(bytes,length);
    if(part==Packet::Error) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if(part==Packet::Complete) accept();
    return 0;
}
int event(ble_gap_event*,void*);
void advertise() {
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
       ble_gap_adv_start(addressType,nullptr,BLE_HS_FOREVER,&params,event,nullptr))
        ESP_LOGE(tag,"BLE advertising failed");
    else ESP_LOGI(tag,"BLE available");
}
int event(ble_gap_event *e,void*) {
    if(e->type==BLE_GAP_EVENT_CONNECT && !e->connect.status) {
        openLink();
        selectedPart=-1;
        frame.reset();
        esp_fill_random(challenge,sizeof challenge);
    } else if(e->type==BLE_GAP_EVENT_DISCONNECT || e->type==BLE_GAP_EVENT_CONNECT) {
        linkReady=false;
        mbedtls_platform_zeroize(linkKey,sizeof linkKey);
        xQueueReset(direct::commands);
        current=0; pending=0;
        memset(proof,0,sizeof proof);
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
    replies=xQueueCreate(1,sizeof(Answer));
    if(!incoming || !replies || nimble_port_init()!=ESP_OK) return false;
    // Nearby setup only. Limit radio bursts on the USB-powered SuperMini.
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT,ESP_PWR_LVL_N0);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV,ESP_PWR_LVL_N0);
    secret=key;
    ble_svc_gap_init(); ble_svc_gatt_init();
    static ble_gatt_chr_def chars[4]{};
    chars[0].uuid=&channel.u;
    chars[0].access_cb=access;
    chars[0].flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE;
    chars[1].uuid=&pairing.u;
    chars[1].access_cb=pairAccess;
    chars[1].flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE;
    chars[2].uuid=&linkUUID.u;
    chars[2].access_cb=linkAccess;
    chars[2].flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE;
    static ble_gatt_svc_def services[2]{};
    services[0].type=BLE_GATT_SVC_TYPE_PRIMARY;
    services[0].uuid=&service.u;
    services[0].characteristics=chars;
    if(ble_svc_gap_device_name_set(name) || ble_gatts_count_cfg(services) ||
       ble_gatts_add_svcs(services)) {nimble_port_deinit();return false;}
    ble_hs_cfg.sync_cb=syncHost;
    nimble_port_freertos_init(host);
    return true;
}
uint32_t requested() {return pending.exchange(0);}
bool connected(uint32_t ticket) {return ticket && current==ticket;}
void answer(uint32_t ticket,const char *digits) {
    if(!connected(ticket)) return;
    Answer a{ticket,{}};
    if(digits) memcpy(a.digits,digits,3);
    xQueueOverwrite(replies,&a);
}
bool take(Network &c) {return incoming && xQueueReceive(incoming,&c,0)==pdTRUE;}
void result(Status status) {state=status;}
void scanned(const Networks &networks) {
    // Reply uses its own random IV and a distinct associated-data label.
    uint8_t context[16]={'W','I','F','I'},key[32];
    memcpy(context+4,scanChallenge,sizeof scanChallenge);
    bool ok=mac(context,sizeof context,key);
    memcpy(context,"SCAN",4);
    esp_fill_random(scanData,12);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    ok=ok && mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,key,256)==0 &&
        mbedtls_gcm_crypt_and_tag(&gcm,MBEDTLS_GCM_ENCRYPT,networks.size,scanData,12,
          context,sizeof context,networks.bytes,scanData+12,16,scanData+12+networks.size)==0;
    mbedtls_gcm_free(&gcm);
    mbedtls_platform_zeroize(key,sizeof key);
    scanSize=ok?28+networks.size:0;
    state=ok?ScanReady:ScanFailed;
}
}
