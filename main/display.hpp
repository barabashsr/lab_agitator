#pragma once
#include "control.hpp"
#include "pair_code.hpp"
#include "temperature.hpp"
#include <cstdio>
#include <cstring>

struct Frame {
    // Each page begins with the I2C data control byte.
    uint8_t pages[8][129]={};
    void rect(int x,int y,int w,int h,bool lit=true) {
        for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i) {
            auto &b=pages[j/8][1+i];
            uint8_t mask=1u<<(j%8);
            if(lit) b|=mask; else b&=~mask;
        }
    }
    static int columns(char c) { return c=='.'||c==':'?1:c==' '?3:5; }
    void text(const char *s,int x,int y,int scale=1,bool right=false,bool lit=true,int width=0) {
        if(!width) width=scale;
        static constexpr char chars[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-+.: ";
        static constexpr uint8_t font[][5]={
            {0x3e,0x41,0x41,0x41,0x3e}, // 0
            {0x0,0x42,0x7f,0x40,0x0}, // 1
            {0x42,0x61,0x51,0x49,0x46}, // 2
            {0x21,0x41,0x45,0x4b,0x31}, // 3
            {0x18,0x14,0x12,0x7f,0x10}, // 4
            {0x27,0x45,0x45,0x45,0x39}, // 5
            {0x3c,0x4a,0x49,0x49,0x30}, // 6
            {0x1,0x71,0x9,0x5,0x3}, // 7
            {0x36,0x49,0x49,0x49,0x36}, // 8
            {0x6,0x49,0x49,0x29,0x1e}, // 9
            {0x7e,0x11,0x11,0x11,0x7e}, // A
            {0x7f,0x49,0x49,0x49,0x36}, // B
            {0x3e,0x41,0x41,0x41,0x22}, // C
            {0x7f,0x41,0x41,0x22,0x1c}, // D
            {0x7f,0x49,0x49,0x49,0x41}, // E
            {0x7f,0x9,0x9,0x9,0x1}, // F
            {0x3e,0x41,0x49,0x49,0x7a}, // G
            {0x7f,0x8,0x8,0x8,0x7f}, // H
            {0x0,0x41,0x7f,0x41,0x0}, // I
            {0x20,0x40,0x41,0x3f,0x1}, // J
            {0x7f,0x8,0x14,0x22,0x41}, // K
            {0x7f,0x40,0x40,0x40,0x40}, // L
            {0x7f,0x2,0xc,0x2,0x7f}, // M
            {0x7f,0x4,0x8,0x10,0x7f}, // N
            {0x3e,0x41,0x41,0x41,0x3e}, // O
            {0x7f,0x9,0x9,0x9,0x6}, // P
            {0x3e,0x41,0x51,0x21,0x5e}, // Q
            {0x7f,0x9,0x19,0x29,0x46}, // R
            {0x46,0x49,0x49,0x49,0x31}, // S
            {0x1,0x1,0x7f,0x1,0x1}, // T
            {0x3f,0x40,0x40,0x40,0x3f}, // U
            {0x1f,0x20,0x40,0x20,0x1f}, // V
            {0x3f,0x40,0x38,0x40,0x3f}, // W
            {0x63,0x14,0x8,0x14,0x63}, // X
            {0x7,0x8,0x70,0x8,0x7}, // Y
            {0x61,0x51,0x49,0x45,0x43}, // Z
            {0x8,0x8,0x8,0x8,0x8}, // -
            {0x8,0x8,0x3e,0x8,0x8}, // +
            {0x60}, // .
            {0x36}, // :
            {0x0,0x0,0x0}, // space
        };
        if(right) {
            x+=width;
            for(auto p=s;*p;++p) x-=(columns(*p)+1)*width;
        }
        for(;*s;++s) {
            auto p=strchr(chars,*s);
            if(!p) continue;
            for(int i=0;i<columns(*s);++i,x+=width)
                for(int j=0;j<7;++j)
                    if(font[p-chars][i]&(1<<j)) rect(x,y+j*scale,width,scale,lit);
            x+=width;
        }
    }
    void centered(const char *s,int x,int y,bool lit=true) {
        int width=-1;
        for(auto p=s;*p;++p) width+=columns(*p)+1;
        text(s,x-width/2,y,1,false,lit);
    }
    void row(bool selected,bool editing,int y,int h,const char *name,const char *number,int size) {
        bool invert=selected && editing;
        if(invert) rect(0,y,128,h);
        else if(selected) rect(0,y+1,2,h-2);
        text(name,5,y+(h-7)/2-(size==3 && cfg::oneWire>=0?6:0),1,false,!invert);
        // Keep the 21-pixel height and leave the temperature column clear.
        text(number,125,y+(h-size*7)/2,size,true,!invert,size==3 && strlen(number)>5?2:size);
    }
    static void speed(char *s,int r) {
        int a=r<0?-r:r;
        snprintf(s,32,"%s%d.%d",r<0?"-":r?"+":"",a/10,a%10);
    }
    static void clock(char *s,int64_t t) {
        snprintf(s,32,"%02d:%02d:%02d",int(t/3600%100),int(t/60%60),int(t%60));
    }
    void renderCode(const PairCode &code,int64_t now) {
        memset(pages,0,sizeof pages);
        for(auto &page:pages) page[0]=0x40;
        centered(code.ticket?"BLUETOOTH PAIRING":"ONLINE PAIRING",64,2);
        text(code.digits,30,12,4);
        char buf[32];
        snprintf(buf,sizeof buf,"EXPIRES IN %d S",int((code.until-now+999)/1000));
        centered(buf,64,43);
        centered("CLICK TO CANCEL",64,55);
    }
    // Nine pixels between STOPPED and the longest right-aligned notice.
    void icon(Connection link) {
        if(link==Connection::Hidden) return;
        if(link==Connection::Offline) {
            for(int i=0;i<7;++i) {
                rect(60+i,2+i,1,1,false);
                rect(66-i,2+i,1,1,false);
            }
            return;
        }
        rect(63,8,1,1,false);
        rect(62,5,3,1,false);
        rect(60,6,2,1,false);rect(65,6,2,1,false);
        if(link==Connection::Online) {
            rect(61,2,5,1,false);
            rect(60,3,1,1,false);rect(66,3,1,1,false);
            rect(59,4,1,1,false);rect(67,4,1,1,false);
        }
    }
    void render(const Controller &c,const char *notice=nullptr,int temperature=Temperature::unavailable,
                Connection link=Connection::Hidden) {
        memset(pages,0,sizeof pages);
        for(auto &page:pages) page[0]=0x40;
        char buf[32];
        rect(0,0,128,11);
        if(c.state==Playing) {
            for(int i=0;i<7;++i) rect(3,2+i,7-2*std::abs(i-3),1,false);
        } else if(c.state==Paused) {
            rect(3,2,2,7,false); rect(7,2,2,7,false);
        } else rect(3,2,7,7,false);
        text(c.slowing()?"SLOWING":c.state==Playing?"PLAY":c.state==Paused?"PAUSED":"STOPPED",14,2,1,false,false);
        icon(link);
        const char *title=c.slowing()?(c.state==Paused?"TO PAUSE":"TO STOP"):
            c.menu!=Home || c.field==Presets?"PRESETS":
            c.field==Pause?(c.state==Playing?"PAUSE":"RESUME"):
            c.edit?(c.field==RPM?"EDIT RPM":"EDIT TIME"):
            c.value.speed<0?"CCW":c.value.speed?"CW":"--";
        text(notice && !c.slowing()?notice:title,125,2,1,true,false);
        if(c.menu!=Home) {
            int n=c.slot;
            snprintf(buf,sizeof buf,"P%d",n+1);
            text(n==cfg::presetCount?"BACK":buf,4,16,2);
            if(n<cfg::presetCount && c.used[n]) {
                speed(buf,c.slots[n].speed); strcat(buf," RPM");
                text(buf,124,14,1,true);
                clock(buf,c.slots[n].seconds);
                text(c.slots[n].seconds?buf:"CONTINUOUS",124,25,1,true);
            } else if(n<cfg::presetCount) text("EMPTY",124,19,1,true);
            rect(2,36,124,1);
            if(c.menu==Slots) {
                centered("TURN TO SELECT",64,40);
                rect(0,51,128,13);
                centered(n==cfg::presetCount?"EXIT":"PRESS FOR OPTIONS",64,54,false);
                return;
            }
            if(c.menu==Actions) centered("CHOOSE ACTION",64,40);
            else {
                snprintf(buf,sizeof buf,c.menu==Confirm?"OVERWRITE P%d":"END RUN FOR P%d",n+1);
                centered(buf,64,40);
            }
            const char *actions[]={"LOAD","SAVE","BACK","CANCEL","OVERWRITE","STOP+LOAD"};
            const int count=c.actionCount();
            for(int i=0;i<count;++i) {
                int x=128*i/count, w=128*(i+1)/count-x;
                bool selected=c.choice==i;
                if(selected) rect(x,51,w,13);
                const char *item=actions[c.actionAt(i)];
                centered(item,x+w/2,54,!selected);
            }
            return;
        }
        speed(buf,c.slowing()?c.driveSpeed:c.value.speed);
        row(c.field==RPM,c.edit,12,26,"RPM",buf,3);
        if constexpr(cfg::oneWire>=0) {
            bool lit=!(c.field==RPM && c.edit);
            char reading[16];
            Temperature::format(reading,temperature);
            text(temperature==Temperature::unavailable?"--.-":reading,30,27,1,true,lit);
            rect(32,27,3,3,lit); rect(33,28,1,1,!lit); // degree sign
            text("C",37,27,1,false,lit);
        }
        bool setting=c.field==Time && c.edit;
        int interval=setting?c.draft:c.value.seconds;
        clock(buf,setting?c.draft:interval?c.left():c.runtime/1000);
        row(c.field==Time,c.edit,39,18,setting?"SET":c.state==Stopped?"TIME":interval?"LEFT":"ELAP",buf,2);
        if(!interval) {
            rect(1,60,26,1);rect(101,60,26,1);text("CONTINUOUS",35,57);
        } else {
            rect(1,58,126,6);rect(2,59,124,4,false);
            if(!setting) rect(3,60,(122*c.elapsed+interval*500LL)/(interval*1000LL),2);
        }
    }
};
