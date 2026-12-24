#include "dial.hpp"
#include <cassert>
#include <cstring>
int main() {
    PairDial p;
    assert(!p.active() && !p.click());
    p.begin(7,50);
    assert(p.until==120050 && p.ticket==7);
    assert(!p.click());
    p.turn(-1);
    assert(!p.click());
    p.turn(1); p.turn(-1);
    assert(!p.click());
    for(int i=1;i<=3;i++) {
        for(int j=0;j<i;j++) p.turn(1);
        assert(p.click()==(i==3));
    }
    assert(!p.click() && !strcmp(p.digits,"090123"));
    p.clear();
    assert(!p.active() && !p.ticket && !strcmp(p.digits,"000000"));
    p.begin(0,0);
    assert(p.active() && !p.ticket && p.index==0);
}
