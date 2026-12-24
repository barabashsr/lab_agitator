#include "display.hpp"
#include <cassert>
int main() {
    PairCode code;
    Frame f;
    assert(!code.active());
    code.begin(7,50,34);
    assert(code.until==120050 && code.ticket==7 && !strcmp(code.digits,"034"));
    f.renderCode(code,50);
    code.clear();
    assert(!code.active() && !code.digits[0]);
    code.begin(0,0,999999);
    assert(code.active() && !code.ticket && !strcmp(code.digits,"999"));
    f.renderCode(code,119999);
    assert(connection("pair")==Connection::Offline && connection("wifi")==Connection::Offline);
    assert(connection("broker")==Connection::Wifi && connection("clock")==Connection::Wifi);
    assert(connection("online")==Connection::Online);
    assert(connection("stale")==Connection::Wifi);
    Controller c;
    Frame prev;
    prev.render(c,"SAVE ERROR");
    for(auto link:{Connection::Offline,Connection::Wifi,Connection::Online}) {
        f.render(c,"SAVE ERROR",Temperature::unavailable,link);
        assert(memcmp(&prev,&f,sizeof f));
        for(int x=0;x<128;++x) if(x<58 || x>68)
            for(int y=0;y<8;++y) assert(prev.pages[y][x+1]==f.pages[y][x+1]);
        prev=f;
    }
}
