#pragma once
#include "config.hpp"
#include <algorithm>
#include <cstdint>

// One tick per interrupt. Units are tenths of RPM and milliseconds.
struct Motion {
    int speed=0;
    int64_t next=0;
    int update(int target,int64_t now,bool halt=false,int64_t remainingMs=-1) {
        // A fault or an expired deadline must never extend the run.
        if(halt || remainingMs==0) { speed=0; next=now; return 0; }
        if(remainingMs>0) {
            // Reserve enough time to decelerate within the programmed interval.
            int limit=int(remainingMs/cfg::rampMsPerTenth);
            target=std::clamp(target,-limit,limit);
        }
        if(now>=next && speed!=target) {
            speed+=speed<target?1:-1;
            next=now+cfg::rampMsPerTenth;
        }
        return speed;
    }
};
struct Pulse {
    uint32_t phase=0;
    inline __attribute__((always_inline)) bool tick(uint32_t increment) {
        if(!increment) {phase=0; return false;}
        phase+=increment;
        if(phase<600*cfg::tickHz) return false;
        phase-=600*cfg::tickHz;
        return true;
    }
};
