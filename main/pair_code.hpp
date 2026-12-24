#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

// Ticket zero identifies a code sent to the server by the online board.
struct PairCode {
    uint32_t ticket=0, request=0;
    int64_t until=0;
    char digits[4]={};
    bool active() const { return until!=0; }
    void begin(uint32_t source,int64_t now,uint32_t number,uint32_t sequence=0) {
        ticket=source;
        request=sequence;
        until=now+120000;
        snprintf(digits,sizeof digits,"%03u",unsigned(number%1000));
    }
    void clear() {*this=PairCode{};}
};

enum class Connection { Hidden, Offline, Wifi, Online };
inline Connection connection(const char *state) {
    if(!strcmp(state,"online")) return Connection::Online;
    if(!strcmp(state,"clock") || !strcmp(state,"broker") || !strcmp(state,"stale")) return Connection::Wifi;
    return Connection::Offline;
}
