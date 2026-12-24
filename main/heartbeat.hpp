#pragma once
#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace lab {
// A server receipt echoes the device's own monotonic sample time. Receiving
// delayed frames after an outage must not make an old observation look new.
struct Heartbeat {
    static constexpr uint32_t liveMs=4000, reconnectMs=12000;
    std::atomic<uint32_t> sent{0}, confirmed{0}, sampled{0}, progress{0}, floor{0};
    void reset(uint32_t now) {
        floor=sent.load();
        sampled=0;
        progress=now;
    }
    bool receive(const char *data,size_t len,uint64_t boot,int64_t now) {
        if(len>=64 || len<25 || memchr(data,0,len)) return false;
        char line[64],prefix[24];
        memcpy(line,data,len); line[len]=0;
        snprintf(prefix,sizeof prefix,"seen %016" PRIx64 " ",boot);
        uint64_t seq,ms;
        int n=0;
        if(strncmp(line,prefix,22) ||
           sscanf(line+22,"%10" SCNu64 " %16" SCNu64 "%n",&seq,&ms,&n)!=2 ||
           n+22!=int(len) || seq<=floor.load() || seq<=confirmed.load() || seq>sent.load() ||
           !ms || ms>uint64_t(now) || uint64_t(now)-ms>=liveMs) return false;
        confirmed=uint32_t(seq);
        sampled=uint32_t(ms);
        progress=uint32_t(now);
        return true;
    }
    bool live(uint32_t now) const {
        auto t=sampled.load();
        return t && now-t<liveMs;
    }
    bool stalled(uint32_t now) const {
        auto elapsed=now-progress.load();
        // A callback can have updated progress since the worker read its clock.
        return elapsed>=reconnectMs && elapsed<0x80000000u;
    }
};
}
