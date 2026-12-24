#pragma once
#include <cstdint>
#include <cstdio>

// Use signed tenths for both outputs. A failed sample clears the last value.
struct Temperature {
    static constexpr int unavailable=-1000;
    int tenths=unavailable;
    int64_t sampled=0;

    static Temperature fromCelsius(float degrees,int64_t now) {
        if(!(degrees>=-55 && degrees<=125)) return {};
        return {int(degrees*10+(degrees<0?-0.5f:0.5f)),now};
    }

    int at(int64_t now) const {
        return now-sampled<3000 ? tenths : unavailable;
    }

    static void format(char (&out)[16],int value) {
        if(value==unavailable) {
            std::snprintf(out,sizeof out,"NA");
            return;
        }
        int magnitude=value<0?-value:value;
        std::snprintf(out,sizeof out,"%s%d.%d",value<0?"-":"",magnitude/10,magnitude%10);
    }
};

void temperatureTask(void *queue);
