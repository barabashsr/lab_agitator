#pragma once
#include "config.hpp"
#include <algorithm>
#include <cstdint>

struct Setting {
    int speed=0, seconds=0;
    bool valid() const {
        return speed>=-cfg::maxSpeed && speed<=cfg::maxSpeed && seconds>=0 && seconds<=359999;
    }
};

// Only the signed speed and configured interval survive a restart. The worker
// writes a snapshot so edits while flash is busy belong to the next minute.
struct AutoSave {
    Setting saved, pending;
    int64_t next=60000;
    bool restored=false, writing=false;
    uint32_t writes=0;
    bool begin(int64_t now,Setting current) {
        if(now<next || writing) return false;
        next=now+60000;
        if(!current.valid() || (current.speed==saved.speed && current.seconds==saved.seconds))
            return false;
        pending=current;
        writing=true;
        return true;
    }
    void complete(bool ok) {
        writing=false;
        if(ok) { saved=pending; ++writes; }
    }
};
// Slowing is reported while the drive ramps to a pending stop or pause.
enum State {Stopped, Playing, Paused, Slowing};
enum Field {RPM, Time, Presets, Pause};
enum Menu {Home, Slots, Actions, Confirm, ConfirmLoad};
enum Action {Load, Save, Back, Cancel, Overwrite, StopLoad};

// Only a complete, recent frame permits operation. A stalled I2C task
// cannot keep the controller enabled indefinitely.
struct DisplayStatus {
    int address=0;
    int64_t sent=0;
    bool ready(int64_t now) const { return address && now-sent<250; }
};

struct Button {
    enum Event {None, Down, Click, Hold};
    bool raw=true, down=true, consumed=true;
    int64_t since=0, pressed=0;
    // Discard a press even if it is still within the debounce interval.
    // Require a stable release before accepting another press.
    void requireRelease() { *this=Button{}; }
    Event update(bool low,int64_t now) {
        if(low!=raw) {raw=low; since=now;}
        if(raw!=down && now-since>=20) {
            down=raw;
            if(down) { consumed=false; pressed=now; return Down; }
            if(!consumed) return Click;
        }
        if(raw && down && !consumed && now-pressed>=2000) {
            consumed=true; return Hold;
        }
        return None;
    }
};

struct Controller {
    State state=Stopped;
    int driveSpeed=0;
    bool slowing() const { return state!=Playing && driveSpeed!=0; }
    State observed() const { return slowing()?Slowing:state; }
    Field field=RPM;
    Menu menu=Home;
    Setting value, slots[cfg::presetCount];
    bool used[cfg::presetCount]={}, edit=false, changed=false;
    int slot=0, choice=0, draft=0, streak=0, lastDir=0;
    int64_t elapsed=0, runtime=0, lastTurn=0;
    int pendingSave=-1;
    bool playOnRelease=false;
    int left() const { return value.seconds-int(elapsed/1000); }
    int target() const { return state==Playing ? value.speed : 0; }
    void home() {
        menu=Home; field=RPM; edit=changed=false; lastDir=choice=0;
    }
    void stop() {
        state=Stopped; elapsed=runtime=0; playOnRelease=false; home();
    }
    void runButton(Button::Event event) {
        if(event==Button::Down) {
            // Pause immediately. Releasing this same press must not resume.
            playOnRelease=state!=Playing && menu==Home;
            if(state==Playing) { state=Paused; home(); }
        } else if(event==Button::Hold) {
            stop();
        } else if(event==Button::Click && playOnRelease) {
            // Starting and resuming wait for release so a hold never starts motion.
            playOnRelease=false;
            if(!value.speed || menu!=Home) return;
            if(state==Stopped && edit && field==Time) value.seconds=draft;
            home(); state=Playing;
        }
    }
    bool advance(int64_t ms) {
        if(state!=Playing) return false;
        runtime+=ms;
        if(value.seconds && (elapsed+=ms)>=value.seconds*1000LL) {
            stop(); return true;
        }
        return false;
    }
    void setSpeed(int s) {
        // Zero ramps down without changing the run clock or an explicit pause.
        value.speed=std::clamp(s,-cfg::maxSpeed,cfg::maxSpeed);
    }
    void reset() {
        if(menu!=Home || field>Time) return;
        if(field==RPM) setSpeed(0);
        else value.seconds=draft=elapsed=0;
        edit=false;
    }
    bool canLoad() const { return slot<cfg::presetCount && used[slot]; }
    int actionCount() const { return menu==Actions && canLoad()?3:2; }
    Action actionAt(int index) const {
        if(menu==Confirm) return index ? Overwrite : Cancel;
        if(menu==ConfirmLoad) return index ? StopLoad : Cancel;
        if(canLoad() && index==0) return Load;
        return index==int(canLoad()) ? Save : Back;
    }
    Action action() const { return actionAt(choice); }
    void turn(int d,int64_t now) {
        if(menu==Slots) {
            constexpr int count=cfg::presetCount+1;
            slot=(slot+count+d)%count;
        } else if(menu!=Home) {
            int n=actionCount();
            choice=(choice+n+d)%n;
        } else if(!edit) {
            int n=state==Stopped?3:4;
            field=Field((int(field)+n+d)%n);
        } else {
            streak=lastDir==d && now-lastTurn<160 ? std::min(streak+1,20) : 0;
            lastDir=d; lastTurn=now;
            if(field==Time) {
                int step=streak>=20?3600:streak>=10?300:streak>=5?60:5;
                draft=std::clamp(draft+d*step,0,359999);
                changed=true;
            } else {
                int next=value.speed+d*(streak>=6?10:1);
                setSpeed(next*value.speed<0?0:next);
            }
        }
    }
    void press() {
        if(menu==Slots) {
            if(slot==cfg::presetCount) { home(); slot=0; }
            else { menu=Actions; choice=0; }
        } else if(menu!=Home) {
            switch(action()) {
            case Back: case Cancel: menu=Slots; choice=0; break;
            case Load:
                if(state!=Stopped) { menu=ConfirmLoad; choice=0; break; }
                [[fallthrough]];
            case StopLoad: stop(); value=slots[slot]; break;
            case Save:
                if(used[slot]) { menu=Confirm; choice=0; break; }
                [[fallthrough]];
            case Overwrite: pendingSave=slot; home(); break;
            }
        } else if(field==Presets) { menu=Slots; choice=0; }
        else if(field==Pause) {
            if(state==Playing) state=Paused;
            else if(value.speed) state=Playing;
            else field=RPM;
        } else {
            lastDir=0;
            if(field==Time) {
                if(!edit) { draft=left(); changed=false; }
                else if(changed) { value.seconds=draft; elapsed=0; }
            }
            edit=!edit;
        }
    }
};

// Accumulate transitions per physical detent. Opposite edges cancel bounce.
struct Encoder {
    int prev, sum=0;
    uint32_t invalid=0;
    void sync(int ab) { prev=ab; sum=0; }
    int update(int ab) {
        static constexpr int delta[]={0,-1,1,0,1,0,0,-1,-1,0,0,1,0,1,-1,0};
        if((prev^ab)==3) {
            // Both inputs changed. Direction is ambiguous, so start fresh.
            ++invalid; sync(ab); return 0;
        }
        sum+=delta[prev*4+ab]; prev=ab;
        if(sum>=cfg::edgesPerClick || sum<=-cfg::edgesPerClick) {
            int d=sum>0?1:-1; sum=0; return d*cfg::encoderSign;
        }
        return 0;
    }
};
