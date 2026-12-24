#pragma once
#include "control.hpp"
#include "temperature.hpp"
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
    char state[64], availability[64];
    bool init(const char *id) {
        if(!validId(id)) return false;
        snprintf(state,sizeof(state),"lab/v1/agitator/%s/state",id);
        snprintf(availability,sizeof(availability),"lab/v1/agitator/%s/availability",id);
        return true;
    }
};

inline bool encode(char *out,size_t len,const Sample &s,const char *id,uint64_t boot,
                   uint32_t sequence,int64_t unixMs) {
    if(!validId(id) || !s.setting.valid()) return false;
    char temp[16];
    Temperature::format(temp,s.temperature);
    const char *state=s.state==Playing?"playing":s.state==Paused?"paused":"stopped";
    int n=snprintf(out,len,
        "{\"v\":1,\"device\":\"%s\",\"boot\":\"%016" PRIx64 "\",\"seq\":%" PRIu32
        ",\"ts_ms\":%" PRId64 ",\"uptime_ms\":%" PRId64 ",\"run\":%" PRIu32
        ",\"state\":\"%s\",\"rpm_tenths\":%d,\"duration_s\":%d,\"interval_elapsed_ms\":%" PRId64
        ",\"active_ms\":%" PRId64 ",\"temp_c\":%s,\"pulses\":%" PRIu32
        ",\"presets\":%d,\"oled_ok\":%s,\"nvs_ok\":%s}",
        id,boot,sequence,unixMs,s.uptime,s.run,state,s.setting.speed,s.setting.seconds,
        s.intervalElapsed,s.active,s.temperature==Temperature::unavailable?"null":temp,
        s.pulses,s.presets,s.oled?"true":"false",s.storage?"true":"false");
    return n>0 && size_t(n)<len;
}

// The device has no MQTT command or subscription interface.
void start();
void offer(const Sample &sample);
const char *status();
}
