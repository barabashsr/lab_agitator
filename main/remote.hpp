#pragma once
#include "control.hpp"
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace lab {
enum class Operation {Start,Pause,Resume,Stop,Set,Load,Save,Reveal};
struct Command {
    uint32_t seq=0, revision=0;
    int64_t sampled=0;
    Operation action{};
    Setting value;
    int slot=0;
};

// Wire format is deliberately fixed and bounded. No partial payloads or defaults.
inline bool decode(const char *data,size_t len,uint64_t boot,Command &out,bool allowReveal=false) {
    if(len<20 || len>=112 || memchr(data,0,len)) return false;
    char line[112], expected[17], name[10]={};
    memcpy(line,data,len);
    line[len]=0;
    snprintf(expected,sizeof expected,"%016" PRIx64,boot);
    if(strncmp(line,expected,16) || line[16]!=' ') return false;
    Command c;
    int n=0;
    uint64_t seq,rev;
    if(sscanf(line+17,"%10" SCNu64 " %10" SCNu64 " %16" SCNd64 " %9[a-z] %5d %7d %3d%n",
              &seq,&rev,&c.sampled,name,&c.value.speed,&c.value.seconds,&c.slot,&n)!=7 ||
       size_t(n+17)!=len || !seq || seq>UINT32_MAX || rev>UINT32_MAX || c.sampled<0 ||
       !c.value.valid() || c.slot<0 || c.slot>cfg::presetCount) return false;
    c.seq=seq; c.revision=rev;
    if(allowReveal && !strcmp(name,"reveal") && !c.slot && !c.value.speed && !c.value.seconds) {
        c.action=Operation::Reveal;
        out=c;
        return true;
    }
    const char *names[]={"start","pause","resume","stop","set","load","save"};
    for(int i=0;i<7;++i) if(!strcmp(name,names[i])) {
        c.action=Operation(i);
        if((i>=5)!=(c.slot!=0)) return false;
        out=c;
        return true;
    }
    return false;
}

struct Remote {
    uint32_t revision=1, ack=0;
    const char *result="none";
    void changed() { ++revision; }
    bool apply(Controller &ui,const Command &c,int64_t now,bool busy) {
        if(c.seq<=ack) return false;
        ack=c.seq;
        result="stale";
        if(now<c.sampled || now-c.sampled>4500 || !c.value.valid()) return false;
        if(c.action!=Operation::Stop) {
            if(ui.slowing()) {result="panel"; return false;}
            if(c.revision!=revision) return false;
            if(c.action!=Operation::Pause && (busy || ui.edit || ui.menu!=Home)) {result="panel"; return false;}
        }
        result="invalid";
        int slot=c.slot-1;
        switch(c.action) {
        case Operation::Stop: ui.stop(); break;
        case Operation::Pause:
            if(ui.state!=Playing) return false;
            ui.state=Paused; ui.home(); break;
        case Operation::Resume:
            if(ui.state!=Paused || !ui.value.speed) return false;
            ui.state=Playing; ui.home(); break;
        case Operation::Start:
            if(ui.state!=Stopped || !c.value.speed) return false;
            ui.stop(); ui.value=c.value; ui.state=Playing; break;
        case Operation::Set:
            if(ui.value.seconds!=c.value.seconds) ui.elapsed=0;
            ui.value=c.value; break;
        case Operation::Load:
            if(slot<0 || slot>=cfg::presetCount || !ui.used[slot]) return false;
            ui.stop(); ui.value=ui.slots[slot]; break;
        case Operation::Save:
            if(slot<0 || slot>=cfg::presetCount) return false;
            ui.pendingSave=slot; break;
        case Operation::Reveal: return false;
        }
        ui.playOnRelease=false;
        changed();
        result="ok";
        return true;
    }
};

// Display requests do not acknowledge motor commands or change settings.
inline bool canReveal(const Controller &ui,const Command &c,const Remote &remote,
                      uint32_t previous,int64_t now,bool busy) {
    return c.action==Operation::Reveal && !busy && ui.observed()==Stopped &&
           !ui.edit && ui.menu==Home && c.revision==remote.revision &&
           c.seq>previous && c.seq>remote.ack && now>=c.sampled && now-c.sampled<=4500;
}

struct Panel {
    uint32_t revision=0, ack=0;
    const char *result="none";
    Setting slots[cfg::presetCount]{};
    bool occupied[cfg::presetCount]{};
};
}
