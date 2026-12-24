#include "display.hpp"
#include "motion.hpp"
#include <cassert>
#include <cstdio>
#include <limits>

// Check raw GPIOs for each harness. XIAO D8 is SDA and D7 is SCL.
#ifdef AGITATOR_XIAO_C6
static_assert(cfg::sda==19 && cfg::scl==17 && cfg::step==20 && cfg::dir==18);
static_assert(!cfg::switchedEnable && cfg::encA==0 && cfg::encB==1 &&
              cfg::push==2 && cfg::start==23 && cfg::oneWire==21);
static_assert(cfg::rfPower==3 && cfg::rfSelect==14 && cfg::edgesPerClick==2);
#else
static_assert(cfg::sda==0 && cfg::scl==1 && cfg::step==3 && cfg::dir==4);
#ifdef AGITATOR_DEVKIT
static_assert(cfg::enable==5 && cfg::encA==6 && cfg::encB==7 && cfg::push==10 && cfg::start==18 && cfg::oneWire<0);
#else
static_assert(!cfg::switchedEnable && cfg::encA==5 && cfg::encB==6 &&
              cfg::push==7 && cfg::start==10 && cfg::oneWire==20);
#endif
#endif

static void tapRun(Controller &c) {
    c.runButton(Button::Down);
    c.runButton(Button::Click);
}

static void testRunButton() {
    Controller c;
    c.value={5,630};
    Button button;
    auto input=[&](bool down,int64_t ms) { c.runButton(button.update(down,ms)); };
    input(false,0); input(false,20);
    input(true,100); input(true,120);
    assert(c.state==Stopped && !c.target());
    input(false,200); input(false,220);
    assert(c.state==Playing && c.target()==5);
    c.advance(26624);
    input(true,26824); input(true,26844);
    assert(c.state==Paused && !c.target() && c.left()==604);
    input(false,27000); input(false,27020);
    c.advance(12000);
    assert(c.state==Paused && c.elapsed==26624 && c.runtime==26624);
    tapRun(c);
    assert(c.state==Playing && c.target()==5 && c.elapsed==26624);
    assert(!c.advance(603375) && c.advance(1));
    assert(c.state==Stopped && c.left()==630);

    // From a menu, pause right away and allow a long press to finish the run.
    tapRun(c); c.advance(1200); c.field=Presets; c.press();
    input(true,40000); input(true,40020);
    assert(c.state==Paused && c.menu==Home && c.elapsed==1200);
    input(true,42019); assert(c.state==Paused);
    input(true,42020); assert(c.state==Stopped && c.left()==630);
    input(false,42200); input(false,42220);
    assert(c.state==Stopped && !c.target() && !c.elapsed && !c.runtime);

    // Holding from stopped or paused never produces a momentary start.
    for(auto state:{Stopped,Paused}) {
        c.state=state;
        c.runButton(Button::Down); assert(!c.target());
        c.runButton(Button::Hold); c.runButton(Button::Click);
        assert(c.state==Stopped && !c.target());
    }
    c.field=Presets; c.press(); tapRun(c);
    assert(c.menu==Slots && c.state==Stopped);
    c.home(); c.field=Time; c.press(); c.draft=0;
    tapRun(c); c.advance(4250); tapRun(c); c.advance(7000);
    assert(c.state==Paused && c.runtime==4250 && !c.value.seconds);
    c.setSpeed(0); tapRun(c); assert(c.state==Paused && !c.target());
    c.setSpeed(-10); tapRun(c); assert(c.target()==-10 && c.runtime==4250);
    c.field=Time; c.press(); c.turn(1,60000);
    tapRun(c); assert(!c.edit && c.state==Paused && !c.value.seconds);
    c.runButton(Button::Down); c.stop(); c.runButton(Button::Click);
    assert(c.state==Stopped && !c.target());
}

static void testZeroSpeed() {
    Controller c;
    c.value={1,10};
    tapRun(c);
    c.advance(1234);
    c.press();
    c.turn(-1,1500);
    assert(c.state==Playing && !c.target() && c.edit);
    c.advance(2000);
    assert(c.left()==7 && c.elapsed==3234 && c.runtime==3234);
    c.turn(-1,3500);
    assert(c.state==Playing && c.target()==-1 && c.elapsed==3234);
    c.turn(1,3700);
    tapRun(c);
    c.advance(2000);
    assert(c.state==Paused && !c.target() && c.elapsed==3234);
    c.press(); c.turn(1,6100);
    assert(c.state==Paused && c.value.speed==1 && !c.target());
    tapRun(c);
    assert(c.target()==1);
    c.reset();
    assert(c.state==Playing && !c.target());
    assert(!c.advance(6765) && c.advance(1));
    c.setSpeed(5);
    assert(c.state==Stopped && !c.target() && c.left()==10);

    c.value.seconds=0;
    tapRun(c); c.reset(); c.advance(5000);
    assert(c.state==Playing && !c.target() && c.runtime==5000);
    c.setSpeed(-5);
    assert(c.target()==-5 && c.runtime==5000);
}

static void testPresetSlots() {
    static_assert(cfg::presetCount==10);
    Controller c;
    c.field=Presets; c.press();
    for(int i=0;i<cfg::presetCount;++i) {
        char key[16];
        snprintf(key,sizeof(key),"p%d",i+1);
        assert(!strcmp(cfg::presetKeys[i],key));
        assert(c.slot==i && !c.canLoad());
        c.press(); c.press();
        assert(c.pendingSave==i && c.menu==Home);
        c.pendingSave=-1;
        c.used[i]=true; c.slots[i]={-i,i*5};
        c.field=Presets; c.press(); c.turn(1,0);
    }
    assert(c.slot==10 && !c.canLoad());
    c.turn(1,0); assert(c.slot==0);
    c.turn(-1,0); c.turn(-1,0);
    assert(c.slot==9 && c.canLoad());
    c.press(); c.press();
    assert(c.state==Stopped && c.value.speed==-9 && c.value.seconds==45);
    c.field=Presets; c.press(); c.press(); c.turn(1,0); c.press();
    assert(c.action()==Cancel); c.turn(1,0); c.press();
    assert(c.pendingSave==9 && c.slots[0].seconds==0);
    c.field=Presets; c.press(); c.turn(1,0); c.press();
    assert(c.menu==Home && c.slot==0);
}

static void testLoad() {
    for(auto state:{Stopped,Paused,Playing}) {
        Controller c;
        c.value={5,20};
        c.state=state;
        c.elapsed=c.runtime=state==Stopped?0:1500;
        c.field=Presets; c.press(); c.press();
        assert(c.actionCount()==2 && c.action()==Save && c.actionAt(1)==Back);
        c.turn(1,100); c.press();
        c.used[0]=true; c.slots[0]={-12,31};
        c.press();
        assert(c.actionCount()==3 && c.action()==Load && c.actionAt(1)==Save && c.actionAt(2)==Back);
        c.press();
        if(state!=Stopped) {
            assert(c.menu==ConfirmLoad && c.action()==Cancel && c.state==state);
            c.press();
            assert(c.menu==Slots && c.value.speed==5 && c.elapsed==1500 && c.state==state);
            c.press(); c.press(); c.turn(1,200);
            assert(c.action()==StopLoad);
            c.press();
        }
        assert(c.menu==Home && c.value.speed==-12 && c.left()==31 && !c.runtime);
        assert(c.state==Stopped && !c.target() && c.pendingSave<0);
    }
}

static void testAutoSave() {
    AutoSave a;
    Controller c;
    assert(!a.begin(60000,c.value)); // first boot with defaults leaves flash untouched
    c.value={-28,900};
    tapRun(c); c.advance(50000);
    c.field=Time; c.press(); c.turn(1,110000);
    assert(c.draft==855 && c.left()==850);
    assert(!a.begin(119999,c.value));
    assert(a.begin(120000,c.value) && a.pending.seconds==900);
    c.press(); // edit confirmed after the snapshot
    assert(!a.begin(120001,c.value));
    a.complete(true);
    assert(a.writes==1 && a.saved.seconds==900 && a.saved.speed==-28);
    assert(a.begin(180000,c.value));
    a.complete(false);
    assert(a.writes==1 && a.saved.seconds==900);
    assert(!a.begin(180001,c.value) && !a.begin(239999,c.value));
    assert(a.begin(240000,c.value));
    a.complete(true);
    assert(a.saved.seconds==855 && a.writes==2);
    c.advance(60000);
    assert(!a.begin(300000,c.value));
    c.setSpeed(5); c.setSpeed(-28);
    assert(!a.begin(360000,c.value));
    Controller boot;
    boot.value=a.saved;
    assert(!boot.target() && boot.state==Stopped && !boot.runtime && boot.left()==855);
    assert(boot.value.speed==-28 && !boot.used[0]);
    assert(!a.begin(420000,{cfg::maxSpeed+1,60}) && !a.begin(480000,{0,360000}));
    assert(a.begin(540000,{})); // clearing both values replaces an old saved setting
    a.complete(true);
    assert(!a.begin(600000,{}) && a.writes==3);
}

static void testEncoderEdges() {
    // Two changes can occur between reads of the old polling loop. The
    // intermediate samples make the direction unambiguous in either order.
    constexpr int phases[]={0,2,3,1};
    for(int phase=0;phase<4;++phase) {
        for(int direction:{1,-1}) {
            Encoder e{phases[phase]};
            int total=0;
            int pos=phase;
            for(int click=0;click<12;++click) {
                for(int edge=0;edge<cfg::edgesPerClick;++edge) {
                    int next=(pos+direction+4)%4;
                    if(edge==0) {
                        assert(!e.update(phases[next]));
                        assert(!e.update(phases[pos])); // contact bounce
                    }
                    pos=next;
                    total+=e.update(phases[pos]);
                    assert(!e.update(phases[pos])); // duplicate interrupt
                }
                assert(total==(click+1)*direction*cfg::encoderSign);
            }
            assert(!e.invalid && !e.sum);
        }
    }
    Encoder e{0};
    assert(!e.update(2) && !e.update(1));
    assert(e.invalid==1 && !e.sum);
    assert(!e.update(0));
    e.sync(3); // queue overflow discards partial progress
    assert(!e.sum && e.prev==3 && e.invalid==1);
    int total=0;
    for(int ab:{1,0,2,3}) total+=e.update(ab);
    assert(total==4/cfg::edgesPerClick && e.invalid==1);
}

int main() {
    testEncoderEdges();
    testRunButton();
    testZeroSpeed();
    testLoad();
    testPresetSlots();
    testAutoSave();
    char text[16];
    auto sample=Temperature::fromCelsius(-0.0625f,1234);
    Temperature::format(text,sample.at(4233));
    assert(!strcmp(text,"-0.1"));
    Temperature::format(text,sample.at(4234));
    assert(!strcmp(text,"NA"));
    assert(Temperature{}.at(0)==Temperature::unavailable);
    assert(Temperature::fromCelsius(23.25f,0).at(0)==233);
    assert(Temperature::fromCelsius(-55,0).at(0)==-550);
    assert(Temperature::fromCelsius(125,0).at(0)==1250);
    for(float t:{-55.1f,125.1f,std::numeric_limits<float>::quiet_NaN()})
        assert(Temperature::fromCelsius(t,0).at(0)==Temperature::unavailable);
    Temperature::format(text,0);
    assert(!strcmp(text,"0.0"));
    DisplayStatus panel;
    assert(!panel.ready(0));
    panel={0x3c,1000};
    assert(panel.ready(1249) && !panel.ready(1250));
    panel={0x3d,2000};
    assert(panel.ready(2001));
    panel={};
    assert(!panel.ready(2002));
    Controller c;
    tapRun(c); assert(c.state==Stopped);
    c.value={125,88440};
    c.turn(1,0); c.reset();
    assert(c.value.seconds==0 && c.value.speed==125);
    tapRun(c); c.advance(5000);
    assert(c.runtime==5000 && c.state==Playing);
    c.press(); c.turn(-1,5000); c.press();
    assert(c.target()==124);
    c.turn(1,5010); c.press(); c.turn(1,5011); c.press();
    assert(c.left()==5 && c.elapsed==0);
    c.advance(1001); c.press(); c.advance(1000); c.press();
    assert(c.left()==3); // no edit leaves countdown running
    c.turn(1,6000); c.press(); c.press(); c.press();
    assert(c.pendingSave==0 && c.value.seconds==5);
    c.slots[0]=c.value; c.used[0]=true; c.pendingSave=-1;
    c.turn(-1,6200); c.press(); c.advance(50000);
    assert(c.state==Paused && c.left()==3 && c.target()==0);
    c.press(); assert(!c.advance(2998)); assert(c.advance(1));
    assert(c.state==Stopped && c.left()==5);
    c.value={-4,9}; c.turn(-1,6300); c.press(); c.press();
    assert(c.action()==Load); c.press();
    assert(c.value.speed==124 && c.value.seconds==5 && c.target()==0);
    tapRun(c); c.turn(1,6400); c.turn(1,6500); c.press(); c.press();
    assert(c.action()==Load); c.turn(1,6550);
    assert(c.action()==Save); c.press(); assert(c.action()==Cancel);
    c.press(); assert(c.pendingSave<0);
    c.press(); c.turn(1,6575); c.press(); c.turn(1,6600); c.press();
    assert(c.pendingSave==0); c.pendingSave=-1;
    c.reset(); assert(c.state==Playing && !c.value.speed && !c.target());
    c.press(); c.turn(-1,6700); c.press();
    assert(c.target()==-1);
    c.turn(1,7000); c.reset();
    assert(c.value.seconds==0 && c.target()==-1);
    c.runButton(Button::Down); c.runButton(Button::Hold); assert(c.state==Stopped);
    Button b;
    b.update(true,0);assert(b.update(true,2100)==Button::None);
    b.update(false,2110);assert(b.update(false,2130)==Button::None);
    b.update(true,2200); assert(b.update(true,2220)==Button::Down);
    assert(b.update(true,4219)==Button::None && b.update(true,4220)==Button::Hold);
    b.update(false,4230);assert(b.update(false,4250)==Button::None);
    // Press Stop just before timeout. Finishing debounce must never restart it.
    assert(b.update(true,5000)==Button::None);
    b.requireRelease();
    assert(b.update(true,5020)==Button::None);
    assert(b.update(true,7050)==Button::None);
    b.update(false,7100); b.update(true,7110); // bouncing release
    assert(b.update(true,7140)==Button::None);
    b.update(false,7200); assert(b.update(false,7220)==Button::None);
    b.update(true,7300); assert(b.update(true,7320)==Button::Down);
    b.requireRelease(); // display went offline with encoder pressed
    b.update(false,7330); assert(b.update(false,7350)==Button::None);
    Encoder e{0};
    int clicks=0;
    for(int ab:{2,0,2,3,1,0}) clicks+=e.update(ab);
    assert(clicks==4/cfg::edgesPerClick);
    for(int ab:{1,3,2,0}) clicks+=e.update(ab);
    assert(clicks==0);
#ifndef AGITATOR_DEVKIT
    // Six slow physical detents on the bench encoder produce three AB cycles.
    Controller bench;
    bench.press();
    int64_t stamp=0;
    for(int ab:{2,3,1,0,2,3,1,0,2,3,1,0}) {
        int d=e.update(ab);
        if(d) bench.turn(d,stamp);
        stamp+=250;
    }
    assert(bench.value.speed==6 && bench.target()==0);
    assert(e.update(1)==0 && e.update(3)==-1);
    assert(e.update(1)==0 && e.update(3)==0); // reverse and bounce back
#endif
    Motion m;
    for(int i=0;i<5;i++) assert(m.update(5,i*5)==i+1);
    for(int i=0;i<10;i++) assert(m.update(-5,25+i*5)==4-i);
    assert(m.update(0,71)==-5);
    for(int i=0;i<5;i++) assert(m.update(0,75+i*5)==-4+i);
    static_assert(cfg::maxSpeed==1500);
    for(int sign:{1,-1}) {
        Motion ramp;
        int top=sign*cfg::maxSpeed;
        for(int ms=0;ms<7500;ms++)
            assert(ramp.update(top,ms)==sign*(ms/5+1));
        for(int ms=7500;ms<15000;ms++)
            assert(ramp.update(0,ms)==sign*(14999-ms)/5);
        assert(!ramp.speed);
        // A short timed run starts braking before the deadline.
        int peak=0;
        for(int ms=0;ms<=10000;ms++) {
            int previous=ramp.speed;
            int speed=ramp.update(top,15000+ms,false,10000-ms);
            assert(std::abs(previous-speed)<=1);
            peak=std::max(peak,std::abs(speed));
        }
        assert(peak==1000 && !ramp.speed);
        assert(ramp.update(top,26000)==sign);
        assert(ramp.update(0,26001,true)==0); // fault cuts STEP immediately
        Controller braking;
        braking.value.speed=braking.driveSpeed=top;
        braking.state=Playing;
        braking.runButton(Button::Down);
        assert(braking.observed()==Slowing && braking.state==Paused);
        braking.runButton(Button::Hold);
        assert(braking.observed()==Slowing && braking.state==Stopped);
        braking.driveSpeed=0;
        assert(braking.observed()==Stopped);
        assert(!Setting({top+sign,10}).valid());
    }
    for(int rpm:{1,5,10,125,cfg::maxSpeed}) {
        Pulse p; int count=0; bool prev=false;
        for(int i=0;i<60*cfg::tickHz;i++) {
            bool high=p.tick(rpm*cfg::stepsPerRev*cfg::microsteps);
            assert(!(prev&&high)); count+=high; prev=high;
        }
        assert(count==rpm*cfg::stepsPerRev*cfg::microsteps/10);
        assert(!p.tick(0) && !p.phase);
    }
    Frame f;
    for(int rpm:{-1500,-1000,-999,0,999,1000,1500}) for(bool edit:{false,true}) {
        c.stop(); c.value={rpm,10}; c.edit=edit;
        Frame baseline;
        baseline.render(c);
        for(int temp:{-550,-1,0,245,1250}) {
            f.render(c,nullptr,temp);
            // Only the temperature area may differ, including in an inverted row.
            int changed=0;
            for(int y=0;y<64;y++) for(int x=0;x<128;x++) {
                if((f.pages[y/8][x+1]^baseline.pages[y/8][x+1])&(1<<(y%8))) {
                    assert(x>=5 && x<30 && y>=27 && y<34);
                    changed++;
                }
            }
            assert((changed>0)==(cfg::oneWire>=0));
        }
    }
    for(int r:{-1500,-999,-1,0,1,999,1500}) for(int s:{0,1,88440,359999}) {
        c.value={r,s};c.stop();tapRun(c);
        for(int i=0;i<4;i++) {
            f.render(c); c.press(); f.render(c); c.press(); c.turn(1,7100);
        }
        for(int j=0;j<=cfg::presetCount;j++) {
            c.slot=j; c.menu=Slots; f.render(c);
            if(j<cfg::presetCount) {
                for(auto menu:{Actions,Confirm,ConfirmLoad}) {
                    c.menu=menu;
                    for(c.choice=0;c.choice<c.actionCount();++c.choice) f.render(c);
                }
            }
        }
        for(auto &page:f.pages) assert(page[0]==0x40);
    }
    puts("Control, input, motion, temperature and display checks passed.");
}
