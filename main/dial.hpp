#pragma once
#include <cstdint>

// A pairing dialog owns the knob until the last digit, cancellation or expiry.
// Ticket zero denotes a code sent to the broker over the device's live session.
struct PairDial {
    uint32_t ticket=0;
    int64_t until=0;
    unsigned index=0;
    char digits[7]="000000";
    bool active() const { return until!=0; }
    void begin(uint32_t source,int64_t now) {
        *this=PairDial{};
        ticket=source;
        until=now+120000;
    }
    void turn(int d) {
        if(active() && index<6) digits[index]=char('0'+(digits[index]-'0'+d+10)%10);
    }
    bool click() {return active() && index<6 && ++index==6;}
    void clear() {*this=PairDial{};}
};
