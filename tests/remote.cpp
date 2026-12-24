#include "remote.hpp"
#include <cassert>
using namespace lab;
int main() {
    Controller ui;
    Remote r;
    Command c;
    auto parse=[&](const char *s){return decode(s,strlen(s),1,c);};
    assert(!parse("0000000000000002 1 1 100 start 1 10 0"));
    assert(parse("0000000000000001 1 1 100 start -1500 10 0"));
    assert(parse("0000000000000001 1 1 100 start 1500 10 0"));
    assert(!parse("0000000000000001 1 1 100 start -1501 10 0"));
    assert(!parse("0000000000000001 1 1 100 start 1501 10 0"));
    assert(!parse("0000000000000001 1 1 100 start 1 10 0x"));
    assert(!parse("0000000000000001 1 1 100 load 0 0 11"));
    assert(parse("0000000000000001 1 1 100 start -1 10 0"));
    assert(!r.apply(ui,c,4601,false));
    assert(!r.apply(ui,c,101,false)); // replay
    ++c.seq;
    assert(!r.apply(ui,c,102,true));
    ++c.seq;
    r.changed();
    assert(!r.apply(ui,c,103,false)); // local action
    auto send=[&](Operation a) {
        ++c.seq; c.revision=r.revision; c.action=a;
        return r.apply(ui,c,110,false);
    };
    assert(send(Operation::Start) && ui.target()==-1);
    assert(!send(Operation::Start));
    ui.advance(2000);
    assert(send(Operation::Pause) && ui.target()==0);
    ui.advance(1000);
    assert(ui.elapsed==2000 && send(Operation::Resume));
    c.value.speed=0;
    assert(send(Operation::Set) && ui.state==Playing && ui.elapsed==2000);
    ui.advance(1000);
    c.value={2,12};
    assert(send(Operation::Set) && ui.elapsed==0 && ui.runtime==3000);
    assert(ui.advance(12000) && ui.state==Stopped); // no link required
    c.slot=10;
    assert(!send(Operation::Load));
    assert(send(Operation::Save) && ui.pendingSave==9);
    ui.used[9]=true; ui.slots[9]={-7,410};
    assert(send(Operation::Start) && send(Operation::Load) && ui.state==Stopped && ui.value.speed==-7);
    assert(send(Operation::Stop));
    ui.driveSpeed=-1250;
    c.slot=0;
    assert(!send(Operation::Start) && !send(Operation::Set));
    assert(send(Operation::Stop));
    ui.driveSpeed=0;
    const char *reveal="0000000000000001 100 1 101 reveal 0 0 0";
    assert(!parse(reveal)); // Local BLE command decoder
    assert(lab::decode(reveal,strlen(reveal),1,c,true));
    assert(!canReveal(ui,c,r,0,110,false)); // revision mismatch
    c.revision=r.revision;
    assert(canReveal(ui,c,r,0,110,false));
    assert(!canReveal(ui,c,r,0,110,true));
    assert(!canReveal(ui,c,r,c.seq,110,false));
    assert(!canReveal(ui,c,r,0,4602,false));
    ui.edit=true;
    assert(!canReveal(ui,c,r,0,110,false));
    ui.edit=false;ui.menu=Slots;
    assert(!canReveal(ui,c,r,0,110,false));
    ui.menu=Home;
    for(auto state:{Playing,Paused}) {
        ui.state=state;
        assert(!canReveal(ui,c,r,0,110,false));
    }
    puts("Remote guards, ten slots, timer, pause, replay and expiry checks passed.");
}
