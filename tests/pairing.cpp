#include "pairing.hpp"
#include <cassert>
#include <cstdio>

int main() {
    assert(setup::open(0) && setup::open(299999) && !setup::open(300000));
    setup::Packet p;
    uint8_t part[20]{};
    part[0]=1;
    assert(p.append(part,20)==p.Error);
    part[0]=0;
    assert(p.append(part,20)==p.More);
    part[0]=0x82;
    assert(p.append(part,20)==p.Error);
    for(int i=0;i<6;++i) {
        part[0]=i;
        assert(p.append(part,20)==p.More);
    }
    part[0]=0x86;
    assert(p.append(part,11)==p.Complete && p.size==124);
    p.reset();
    assert(p.append(part,11)==p.Error);
    part[0]=0x80;
    assert(p.append(part,11)==p.Error);
    setup::Network w;
    uint8_t payload[96];
    memset(payload,'x',sizeof payload);
    payload[0]=32;
    assert(w.unpack(payload,96) && w.valid() && strlen(w.ssid)==32 && strlen(w.password)==63);
    payload[0]=33;
    assert(!w.unpack(payload,96));
    payload[0]=1;
    assert(w.unpack(payload,10) && strlen(w.ssid)==1 && strlen(w.password)==8);
    assert(!w.unpack(payload,9) && !w.unpack(payload,96));
    payload[3]=0;
    assert(!w.unpack(payload,10));
    setup::Networks list;
    list.add(reinterpret_cast<const uint8_t*>(""),-90);
    list.add(reinterpret_cast<const uint8_t*>("Lab"),-39);
    list.add(reinterpret_cast<const uint8_t*>("Lab"),-80);
    assert(list.bytes[0]==1 && list.size==6 && list.bytes[1]==3 && int8_t(list.bytes[2])==-39);
    uint8_t name[34]{};
    memset(name,'x',33);
    list.add(name,-40);
    assert(list.bytes[0]==1);
    name[32]=0;
    for(int i=0;i<20;++i){name[0]='A'+i;list.add(name,-50);}
    assert(list.bytes[0]==12 && list.size==6+11*34);
    assert(!w.unpack(setup::scanRequest,sizeof setup::scanRequest));
    puts("BLE window, chunk ordering and Wi-Fi length tests passed.");
}
