#pragma once
#include <cstdint>
#include <cstring>

namespace setup {
constexpr int64_t windowMs=300000;
inline bool open(int64_t uptime) {return uptime>=0 && uptime<windowMs;}
enum Status : uint8_t { Ready, Joining, Saved, Failed, Busy, Storage, Invalid,
                        Scanning, ScanReady, ScanFailed, NotFound, AuthFailed, Incompatible };

// Driver returns APs strongest-first. Keep the first radio for each name.
// Format: count, then (byte length, signed dBm, SSID bytes) per network.
struct Networks {
    static constexpr unsigned limit=12;
    uint8_t bytes[1+limit*34]{};
    size_t size=1;
    void add(const uint8_t *ssid,int8_t rssi) {
        size_t n=strnlen(reinterpret_cast<const char*>(ssid),33);
        if(!n || n>32 || bytes[0]>=limit) return;
        for(size_t off=1;off<size;off+=2+bytes[off])
            if(bytes[off]==n && !memcmp(bytes+off+2,ssid,n)) return;
        ++bytes[0];
        bytes[size++]=uint8_t(n);
        bytes[size++]=uint8_t(rssi);
        memcpy(bytes+size,ssid,n);
        size+=n;
    }
};
constexpr uint8_t scanRequest[]={0,'S','C','A','N','-','W','I','F','I'};

struct Network {
    char ssid[33]{}, password[64]{};
    bool valid() const {
        return ssid[0] && !ssid[32] && !password[63] && strlen(password)>=8;
    }
    bool unpack(const uint8_t *plain,size_t length) {
        if(length<10 || length>96 || !plain[0] || plain[0]>32 ||
           length<1u+plain[0]+8 || length>1u+plain[0]+63 ||
           memchr(plain,0,length)) return false;
        *this={};
        memcpy(ssid,plain+1,plain[0]);
        memcpy(password,plain+1+plain[0],length-1-plain[0]);
        return true;
    }
};

// One index byte per ATT write. Works at the minimum 23-byte MTU.
struct Packet {
    uint8_t bytes[12+96+16]{};
    size_t size=0;
    uint8_t index=0;
    void reset() {size=0; index=0;}
    enum Part {Error, More, Complete};
    Part append(const uint8_t *part,size_t n) {
        if(n<2 || n>20) {reset();return Error;}
        uint8_t i=part[0]&127;
        if(!i) reset();
        if(i!=index || size+n-1>sizeof(bytes)) {reset();return Error;}
        memcpy(bytes+size,part+1,n-1);
        size+=n-1;
        ++index;
        if(!(part[0]&128)) return More;
        index=0;
        return size>=12+10+16?Complete:Error;
    }
};

bool start(const uint8_t *key);
uint32_t requested();
bool connected(uint32_t ticket);
void answer(uint32_t ticket,const char *digits);
bool take(Network &candidate);
void result(Status status);
void scanned(const Networks &networks);
void expire(int64_t uptime);
}
