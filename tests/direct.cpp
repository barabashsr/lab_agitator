#include "direct.hpp"
#include <cassert>
int main() {
    lab::Sample s{};
    s.panel={5,3,"ok"};
    s.setting={-15,15};
    s.temperature=-1000;
    s.storage=s.oled=true;
    char out[400];
    assert(direct::encode(out,sizeof out,s,7)>0);
    assert(!strcmp(out,"[7,5,0,3,\"ok\",0,-15,15,0,0,0,-1000,1,1,[null,null,null,null,null,null,null,null,null,null],0]"));
    s.uptime=s.active=s.intervalElapsed=INT64_MAX;
    s.state=Slowing; s.driveSpeed=-1500;
    for(int i=0;i<10;++i){s.panel.slots[i]={-1500,359999};s.panel.occupied[i]=true;}
    assert(direct::encode(out,sizeof out,s,UINT32_MAX)>0);
    assert(strstr(out,"]],-1500]"));
    assert(direct::encode(out,32,s,8)==0);
}
