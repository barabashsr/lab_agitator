#pragma once
#include "control.hpp"
#include "temperature.hpp"
#include "remote.hpp"
#include <cinttypes>
#include <cstdio>

namespace lab {
// One immutable control-loop snapshot. Only the network task formats JSON.
struct Sample {
    int64_t uptime, active, intervalElapsed;
    uint32_t run, pulses;
    State state;
    Setting setting;
    int temperature, presets;
    bool oled, storage;
    Panel panel{};
    int driveSpeed=0;
};

struct Radio {
    int dbm=0,reason=0,reset=0;
    uint32_t wifiDrops=0,connections=0,failed=0,confirmed=0;
};

inline bool validId(const char *id) {
    size_t i=0;
    for(;id[i];++i) {
        char c=id[i];
        if(i>=32 || !((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_'))
            return false;
    }
    return i>0;
}

struct Topics {
    char state[64], availability[64], command[64], pair[64];
    bool init(const char *id) {
        if(!validId(id)) return false;
        snprintf(state,sizeof(state),"lab/v1/agitator/%s/state",id);
        snprintf(availability,sizeof(availability),"lab/v1/agitator/%s/availability",id);
        snprintf(command,sizeof(command),"lab/v1/agitator/%s/command",id);
        snprintf(pair,sizeof(pair),"lab/v1/agitator/%s/pair",id);
        return true;
    }
};

inline bool encode(char *out,size_t len,const Sample &s,const char *id,uint64_t boot,
                   uint32_t sequence,int64_t unixMs,const Radio *radio=nullptr) {
    if(!validId(id) || !s.setting.valid()) return false;
    char temp[16];
    Temperature::format(temp,s.temperature);
    const char *state=s.state==Playing?"playing":s.state==Paused?"paused":s.state==Slowing?"slowing":"stopped";
    int n=snprintf(out,len,
        "{\"v\":1,\"device\":\"%s\",\"boot\":\"%016" PRIx64 "\",\"seq\":%" PRIu32
        ",\"ts_ms\":%" PRId64 ",\"uptime_ms\":%" PRId64 ",\"run\":%" PRIu32
        ",\"state\":\"%s\",\"rpm_tenths\":%d,\"duration_s\":%d,\"interval_elapsed_ms\":%" PRId64
        ",\"active_ms\":%" PRId64 ",\"temp_c\":%s,\"pulses\":%" PRIu32
        ",\"presets\":%d,\"oled_ok\":%s,\"nvs_ok\":%s}",
        id,boot,sequence,unixMs,s.uptime,s.run,state,s.setting.speed,s.setting.seconds,
        s.intervalElapsed,s.active,s.temperature==Temperature::unavailable?"null":temp,
        s.pulses,s.presets,s.oled?"true":"false",s.storage?"true":"false");
    if(n<=0 || size_t(n)>=len) return false;
    if(!s.panel.revision) return true;
    size_t pos=n-1;
    auto add=[&](const char *fmt,auto... args) {
        int size=snprintf(out+pos,len-pos,fmt,args...);
        if(size<0 || size_t(size)>=len-pos) return false;
        pos+=size;
        return true;
    };
    if(radio && !add(",\"hb\":1,\"rssi\":%d,\"wifi_reason\":%d,\"reset\":%d,"
                     "\"wifi_drops\":%" PRIu32 ",\"mqtt_connections\":%" PRIu32
                     ",\"publish_errors\":%" PRIu32 ",\"confirmed\":%" PRIu32,
                     radio->dbm,radio->reason,radio->reset,radio->wifiDrops,
                     radio->connections,radio->failed,radio->confirmed)) return false;
    if(!add(",\"drive_tenths\":%d,\"reveal\":true,\"revision\":%" PRIu32 ",\"ack\":%" PRIu32 ",\"result\":\"%s\",\"slots\":[",
            s.driveSpeed,s.panel.revision,s.panel.ack,s.panel.result)) return false;
    for(int i=0;i<cfg::presetCount;++i) {
        if(i && !add("%s",",")) return false;
        if(!s.panel.occupied[i]) {if(!add("%s","null")) return false;}
        else if(!add("[%d,%d]",s.panel.slots[i].speed,s.panel.slots[i].seconds)) return false;
    }
    return add("%s","]}");
}

// Only the explicitly provisioned WebSocket profile accepts commands.
bool take(Command &command);
bool claimed(const char *digits);
bool submitCode(const char *digits,int64_t now,uint32_t request=0);
void start();
void offer(const Sample &sample);
const char *status();
}
