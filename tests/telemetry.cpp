#include "telemetry.hpp"
#include <cassert>
#include <cstring>

int main() {
    lab::Topics topics;
    assert(!topics.init("") && !topics.init("x/+") && !topics.init("sensor#"));
    assert(!topics.init("123456789012345678901234567890123"));
    assert(topics.init("agitator-01"));
    assert(!strcmp(topics.state,"lab/v1/agitator/agitator-01/state"));
    assert(!strcmp(topics.availability,"lab/v1/agitator/agitator-01/availability"));
    char out[512];
    lab::Sample s{1000,0,0,0,0,Stopped,{-219,410},Temperature::unavailable,10,true,true};
    assert(!lab::encode(out,12,s,"agitator-01",1,1,1));
    assert(!lab::encode(out,sizeof(out),s,"bad\"",1,1,1));
    unsigned seq=0;
    for(auto state:{Stopped,Playing,Paused,Playing,Stopped}) {
        s.state=state;
        if(state==Playing) {
            s.run=1; s.active+=1000; s.intervalElapsed+=1000;
            s.pulses+=1168; s.temperature=231;
        } else if(state==Stopped) {
            s.active=s.intervalElapsed=0;
        }
        assert(lab::encode(out,sizeof(out),s,"agitator-01",0x0123456789abcdefULL,++seq,
                           1700000000000LL+s.uptime));
        puts(out);
        s.uptime+=1000;
    }
    s.uptime=s.active=s.intervalElapsed=INT64_MAX;
    s.pulses=s.run=UINT32_MAX;
    s.setting={-999,359999};
    s.temperature=-550;
    assert(lab::encode(out,sizeof(out),s,"12345678901234567890123456789012",
                       UINT64_MAX,UINT32_MAX,INT64_MAX));
    char full[768];
    s.panel={UINT32_MAX,UINT32_MAX,"storage"};
    for(int i=0;i<cfg::presetCount;++i) {
        s.panel.slots[i]=s.setting;
        s.panel.occupied[i]=true;
    }
    assert(lab::encode(full,sizeof(full),s,"12345678901234567890123456789012",
                       UINT64_MAX,UINT32_MAX,INT64_MAX));
    assert(strstr(full,"\"slots\":[[-999,359999]") && strstr(full,"[-999,359999]]}"));
    assert(!lab::encode(out,sizeof(out),s,"agitator-01",UINT64_MAX,UINT32_MAX,INT64_MAX));
}
