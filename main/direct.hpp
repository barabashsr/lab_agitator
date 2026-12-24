#pragma once
#include "telemetry.hpp"

namespace direct {
// Keep an immutable encrypted read below the 512-byte GATT attribute limit.
// Commands use the same bounded decoder and monotonic clock as MQTT.
inline int encode(char *out,size_t cap,const lab::Sample &s,uint32_t seq) {
    auto &p=s.panel;
    int pos=snprintf(out,cap,"[%" PRIu32 ",%" PRIu32 ",%" PRId64 ",%" PRIu32 ",\"%s\","
        "%d,%d,%d,%" PRId64 ",%" PRId64 ",%" PRIu32 ",%d,%d,%d,[",
        seq,p.revision,s.uptime,p.ack,p.result,int(s.state),s.setting.speed,s.setting.seconds,
        s.intervalElapsed,s.active,s.run,s.temperature,int(s.oled),int(s.storage));
    for(int i=0;i<cfg::presetCount;++i) {
        if(pos<=0 || size_t(pos)>=cap) return 0;
        int n=p.occupied[i]?snprintf(out+pos,cap-pos,"%s[%d,%d]",i?",":"",p.slots[i].speed,p.slots[i].seconds):
                            snprintf(out+pos,cap-pos,"%snull",i?",":"");
        if(n<0) return 0;
        pos+=n;
    }
    if(size_t(pos)+3>cap) return 0;
    memcpy(out+pos,"]]",3);
    return pos+2;
}
bool init();
void offer(const lab::Sample &s);
bool take(lab::Command &cmd);
}
