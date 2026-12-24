#pragma once
#include "pair_code.hpp"
#include "telemetry.hpp"

namespace direct {
// Keep an immutable encrypted read below the 512-byte GATT attribute limit.
// Commands use the same bounded decoder and monotonic clock as MQTT.
inline int encode(char *out,size_t cap,const lab::Sample &s,uint32_t seq,Connection network) {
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
    // Append the OLED's network state. Older panels ignore extra fields.
    const char *path=network==Connection::Online ? "online" :
                     network==Connection::Wifi ? "wifi" :
                     network==Connection::Offline ? "offline" : "unknown";
    int tail=snprintf(out+pos,cap-pos,"],%d,\"%s\"]",s.driveSpeed,path);
    return tail>0 && size_t(pos+tail)<cap ? pos+tail : 0;
}
bool init();
void offer(const lab::Sample &s);
bool take(lab::Command &cmd);
}
