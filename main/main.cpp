#include "display.hpp"
#include "motion.hpp"
#include "telemetry.hpp"
#include "pairing.hpp"
#include "direct.hpp"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "driver/i2c_master.h"
#include "soc/gpio_reg.h"
#include "soc/soc.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <cinttypes>

namespace {
constexpr auto pin(int n) {return static_cast<gpio_num_t>(n);}
constexpr auto EN=pin(cfg::enable), DIR=pin(cfg::dir), STEP=pin(cfg::step);
constexpr auto TAG="agitator";
QueueHandle_t frames, displayResults, reports, temperatures;
QueueHandle_t saveRequests, saveResults;
constexpr int edgeCapacity=128;
QueueHandle_t encoderEdges;
volatile uint32_t droppedEdges=0;
nvs_handle_t store;
bool storageOK=false;
Controller ui;
Motion motion;
Pulse pulse;
volatile uint32_t rate=0;
volatile uint32_t ticks=0, pulses=0;
volatile int heartbeat=0;
volatile bool expired=false;

inline __attribute__((always_inline)) void setEnabled(bool enabled) {
    if constexpr(cfg::switchedEnable) gpio_set_level(EN,enabled!=cfg::enableLow);
}

const char *enableStatus() {
    if constexpr(cfg::switchedEnable) return gpio_get_level(EN)?"1":"0";
    return "fixed"; // Harness configuration, no GPIO readback
}

bool IRAM_ATTR onTick(gptimer_handle_t,const gptimer_alarm_event_data_t*,void*) {
    ticks=ticks+1;
    const int remaining=heartbeat;
    if(remaining) heartbeat=remaining-1;
    if(remaining==1) {
        rate=0;
        setEnabled(false);
        expired=true;
    }
    const bool high=pulse.tick(rate);
    if(high) pulses=pulses+1;
    gpio_set_level(STEP,high);
    return false;
}

void motorInit() {
    setEnabled(false);
    gpio_set_level(STEP,0);
    gpio_set_level(DIR,cfg::cwHigh);
    gpio_config_t outputs={};
    outputs.pin_bit_mask=(1ULL<<DIR)|(1ULL<<STEP);
    if constexpr(cfg::switchedEnable) outputs.pin_bit_mask|=1ULL<<EN;
    outputs.mode=GPIO_MODE_INPUT_OUTPUT; // sample actual pad levels for bench checks
    ESP_ERROR_CHECK(gpio_config(&outputs));
    gptimer_config_t conf={};
    conf.clk_src=GPTIMER_CLK_SRC_DEFAULT;
    conf.direction=GPTIMER_COUNT_UP;
    conf.resolution_hz=1000000;
    gptimer_handle_t timer;
    ESP_ERROR_CHECK(gptimer_new_timer(&conf,&timer));
    gptimer_event_callbacks_t callbacks={};
    callbacks.on_alarm=onTick;
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(timer,&callbacks,nullptr));
    gptimer_alarm_config_t alarm={};
    alarm.alarm_count=1000000/cfg::tickHz;
    alarm.flags.auto_reload_on_alarm=true;
    ESP_ERROR_CHECK(gptimer_set_alarm_action(timer,&alarm));
    ESP_ERROR_CHECK(gptimer_enable(timer));
    ESP_ERROR_CHECK(gptimer_start(timer));
}

void drive(int64_t now,bool halt) {
    static int direction=0;
    static int64_t ready=0;
    auto remaining=ui.state==Playing && ui.value.seconds ? ui.value.seconds*1000LL-ui.elapsed : -1;
    int speed=motion.update(ui.target(),now,halt,remaining);
    ui.driveSpeed=speed;
    int sign=(speed>0)-(speed<0);
    heartbeat=sign?cfg::tickHz/4:0;
    if(!sign) {
        rate=0;
        setEnabled(false);
        direction=0;
    } else if(direction!=sign) {
        rate=0;
        gpio_set_level(DIR,(sign>0)==cfg::cwHigh);
        setEnabled(true);
        direction=sign;
        ready=now+2;
    } else if(now>=ready) {
        rate=std::abs(speed)*cfg::stepsPerRev*cfg::microsteps;
    }
}

void displayTask(void*) {
    i2c_master_bus_config_t config={};
    config.i2c_port=I2C_NUM_0;
    config.sda_io_num=pin(cfg::sda);
    config.scl_io_num=pin(cfg::scl);
    config.clk_source=I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt=7;
    // Keep an unplugged bus idle. A connected 400 kHz panel still needs external pull-ups.
    config.flags.enable_internal_pullup=true;
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&config,&bus));
    const uint8_t init[]={0,0xae,0xd5,0xa0,0xa8,63,0xd3,0,0x40,0x20,2,0xa1,0xc8,
                          0xda,0x12,0x81,0x6f,0xd9,0xd3,0xdb,0x20,0xa4,0xa6,0xaf};
    Frame frame;
    vTaskDelay(pdMS_TO_TICKS(250));
    for(;;) {
        i2c_device_config_t dev={};
        dev.dev_addr_length=I2C_ADDR_BIT_LEN_7;
        dev.scl_speed_hz=400000;
        for(int addr:{0x3c,0x3d}) {
            if(i2c_master_probe(bus,addr,30)==ESP_OK) {dev.device_address=addr; break;}
        }
        if(!dev.device_address) {vTaskDelay(pdMS_TO_TICKS(500));continue;}
        i2c_master_dev_handle_t oled;
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus,&dev,&oled));
        auto send=[&](const uint8_t *data,size_t len) {
            return i2c_master_transmit(oled,data,len,40)==ESP_OK;
        };
        bool ok=send(init,sizeof init);
        while(ok) {
            xQueueReceive(frames,&frame,portMAX_DELAY);
            for(int i=0;i<8 && ok;++i) {
                uint8_t cmd[]={0,uint8_t(0xb0+i),cfg::columnOffset,0x10};
                ok=send(cmd,sizeof cmd) && send(frame.pages[i],129);
            }
            if(ok) {
                DisplayStatus status{dev.device_address,esp_timer_get_time()/1000};
                xQueueOverwrite(displayResults,&status);
            }
        }
        DisplayStatus offline{};
        xQueueOverwrite(displayResults,&offline);
        ESP_ERROR_CHECK(i2c_master_bus_rm_device(oled));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

bool readSetting(const char *key,Setting &out) {
    Setting value;
    size_t size=sizeof(value);
    if(nvs_get_blob(store,key,&value,&size)!=ESP_OK || size!=sizeof(value) || !value.valid())
        return false;
    out=value;
    return true;
}
bool writeSetting(const char *key,const Setting &value) {
    return storageOK && nvs_set_blob(store,key,&value,sizeof(value))==ESP_OK &&
           nvs_commit(store)==ESP_OK;
}
void loadSettings(AutoSave &autosave) {
    storageOK=nvs_flash_init()==ESP_OK && nvs_open("agitator",NVS_READWRITE,&store)==ESP_OK;
    if(!storageOK) {ESP_LOGE(TAG,"NVS unavailable");return;}
    autosave.restored=readSetting("last",autosave.saved);
    ui.value=autosave.saved;
    for(int i=0;i<cfg::presetCount;++i)
        ui.used[i]=readSetting(cfg::presetKeys[i],ui.slots[i]);
}
void autoSaveTask(void*) {
    for(;;) {
        Setting value;
        xQueueReceive(saveRequests,&value,portMAX_DELAY);
        bool ok=writeSetting("last",value);
        xQueueOverwrite(saveResults,&ok);
    }
}
bool saveSlot() {
    int i=ui.pendingSave;
    ui.pendingSave=-1;
    if(i<0 || i>=cfg::presetCount || !writeSetting(cfg::presetKeys[i],ui.value)) return false;
    ui.used[i]=true;
    ui.slots[i]=ui.value;
    return true;
}
bool low(int n) {return !gpio_get_level(pin(n));}
// Take CLK and DT from the same GPIO snapshot, even during a flash write.
inline __attribute__((always_inline)) uint8_t readEncoder() {
    const uint32_t active=~REG_READ(GPIO_IN_REG);
    return (((active>>cfg::encA)&1)<<1)|((active>>cfg::encB)&1);
}
void IRAM_ATTR encoderEdge(void*) {
    const uint8_t ab=readEncoder();
    if(xQueueSendFromISR(encoderEdges,&ab,nullptr)!=pdTRUE)
        droppedEdges=droppedEdges+1;
}
void encoderInit() {
    encoderEdges=xQueueCreate(edgeCapacity,sizeof(uint8_t));
    configASSERT(encoderEdges);
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));
    for(int n:{cfg::encA,cfg::encB}) {
        ESP_ERROR_CHECK(gpio_set_intr_type(pin(n),GPIO_INTR_ANYEDGE));
        ESP_ERROR_CHECK(gpio_isr_handler_add(pin(n),encoderEdge,nullptr));
    }
}

// Keep serial formatting and any waits for a USB host out of the control loop.
struct Report {
    int64_t ms;
    uint32_t ticks, pulses;
    int oled;
    const char *enable;
    int step, dir, detents;
    uint32_t invalid, dropped;
    bool push, start;
    State state;
    Field field;
    bool edit;
    int speed, seconds, presets, temperature, driveSpeed;
    bool restored;
    uint32_t saves;
    const char *notice;
};

void reportTask(void*) {
    Report r;
    const char *states[]={"STOPPED","PLAY","PAUSED","SLOWING"};
    const char *fields[]={"RPM","TIME","PRESETS","PAUSE"};
    for(;;) {
        xQueueReceive(reports,&r,portMAX_DELAY);
        char rpm[32],time[32],temperature[16];
        Frame::speed(rpm,r.speed);
        Frame::clock(time,r.seconds);
        Temperature::format(temperature,r.temperature);
        ESP_LOGI(TAG,"ms=%" PRId64 " state=%s rpm=%s time=%s temp_c=%s field=%s%s oled=%s nvs=%s presets=%d "
                 "restored=%d autosaves=%" PRIu32 " enc=%d enc_bad=%" PRIu32 " enc_drop=%" PRIu32
                 " push=%d start=%d en=%s step=%d dir=%d "
                 "ticks=%" PRIu32 " pulses=%" PRIu32 " drive_tenths=%d mqtt=%s%s%s",
                 r.ms,states[r.state],rpm,time,temperature,fields[r.field],r.edit?"*":"",
                 r.oled==0x3c?"0x3C":r.oled==0x3d?"0x3D":"offline",
                 storageOK?"ready":"failed",r.presets,r.restored,r.saves,r.detents,r.invalid,r.dropped,r.push,r.start,
                 r.enable,r.step,r.dir,r.ticks,r.pulses,r.driveSpeed,lab::status(),r.notice?" ":"",r.notice?r.notice:"");
    }
}
}

extern "C" void app_main() {
    motorInit();
#ifdef AGITATOR_XIAO_C6
    // Seeed's RF switch needs active-low power before selecting the antenna.
    ESP_ERROR_CHECK(gpio_reset_pin(pin(cfg::rfPower)));
    ESP_ERROR_CHECK(gpio_set_level(pin(cfg::rfPower),0));
    ESP_ERROR_CHECK(gpio_set_direction(pin(cfg::rfPower),GPIO_MODE_OUTPUT));
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_ERROR_CHECK(gpio_reset_pin(pin(cfg::rfSelect)));
    ESP_ERROR_CHECK(gpio_set_level(pin(cfg::rfSelect),cfg::externalAntenna));
    ESP_ERROR_CHECK(gpio_set_direction(pin(cfg::rfSelect),GPIO_MODE_OUTPUT));
    ESP_LOGI(TAG,"XIAO ESP32-C6 antenna=%s",cfg::externalAntenna?"external":"onboard");
#endif
    gpio_config_t inputs={};
    for(int p:{cfg::encA,cfg::encB,cfg::push,cfg::start}) inputs.pin_bit_mask|=1ULL<<p;
    inputs.mode=GPIO_MODE_INPUT;
    inputs.pull_up_en=GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&inputs));
    AutoSave autosave;
    loadSettings(autosave);
    frames=xQueueCreate(1,sizeof(Frame));
    displayResults=xQueueCreate(1,sizeof(DisplayStatus));
    reports=xQueueCreate(1,sizeof(Report));
    configASSERT(frames && displayResults && reports);
    BaseType_t created=xTaskCreate(displayTask,"oled",4096,nullptr,2,nullptr);
    ESP_ERROR_CHECK(created==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    created=xTaskCreate(reportTask,"status",4096,nullptr,1,nullptr);
    ESP_ERROR_CHECK(created==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    if(storageOK) {
        saveRequests=xQueueCreate(1,sizeof(Setting));
        saveResults=xQueueCreate(1,sizeof(bool));
        configASSERT(saveRequests && saveResults);
        created=xTaskCreate(autoSaveTask,"autosave",4096,nullptr,1,nullptr);
        ESP_ERROR_CHECK(created==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    }
    if constexpr(cfg::oneWire>=0) {
        temperatures=xQueueCreate(1,sizeof(Temperature));
        if(!temperatures || xTaskCreate(temperatureTask,"probe",4096,temperatures,1,nullptr)!=pdPASS)
            ESP_LOGE(TAG,"Temperature task unavailable");
    }
    lab::start();
    vTaskPrioritySet(nullptr,5);
    Encoder encoder{readEncoder()};
    encoderInit();
    Button start,push;
    static Frame frame;
    int64_t last=esp_timer_get_time()/1000, redraw=0, until=0;
    int64_t reportAt=last+1000;
    uint32_t runNumber=0;
    lab::Remote remote,nearby;
    PairCode code;
    uint32_t lastReveal=0;
    State previous=Stopped;
    int64_t nextSample=0;
    int detents=0;
    uint32_t drops=0;
    DisplayStatus display;
    Temperature temperature;
    bool online=false;
    const char *notice=nullptr;
    for(;;) {
        xQueueReceive(displayResults,&display,0);
        int64_t now=esp_timer_get_time()/1000;
        bool ready=display.ready(now);
        bool ended=ui.advance(now-last);
        last=now;
        auto button=start.update(low(cfg::start),now);
        auto click=push.update(low(cfg::push),now);
        bool input=button!=Button::None || click!=Button::None;
        bool report=ready!=online || expired || ended || now>=reportAt;
        bool allowTurn=false;
        const bool blocked=!ready || !online || expired || ended;
        if(uint32_t ticket=setup::requested()) {
            if(!blocked && !code.active() && ui.observed()==Stopped && ui.menu==Home &&
               !ui.edit && !input && !start.down && !push.down && setup::connected(ticket)) {
                code.begin(ticket,now,esp_random());
                setup::answer(ticket,code.digits);
                input=true;
            } else setup::answer(ticket,nullptr);
        }
        if(code.active() && (blocked || now>=code.until || start.down ||
               (code.ticket ? !setup::connected(code.ticket) :
                 strcmp(lab::status(),"online") || lab::claimed(code.digits)) ||
               click==Button::Hold || click==Button::Click)) {
            if(code.ticket) setup::answer(code.ticket,nullptr);
            else lab::submitCode("cancel",now,code.request);
            code.clear();
            start.requireRelease();
            push.requireRelease();
            ui.playOnRelease=false;
            button=click=Button::None;
            input=true;
        }
        if(blocked) {
            ui.stop();
            if(ready) {
                start.requireRelease();
                push.requireRelease();
            }
            if(expired) {notice="WATCHDOG"; until=now+1200;}
            expired=false;
        } else if(ui.slowing()) {
            // Keep the original hold alive so a pause can become a full stop.
            if(button==Button::Hold) ui.stop();
            ui.playOnRelease=false;
            push.requireRelease();
        } else if(code.active()) {
            // The display owns both controls until dismissal. Never start on release.
            allowTurn=false;
        } else if(button!=Button::None || start.down) {
            push.requireRelease();
            if(button==Button::Click && ui.playOnRelease && !ui.value.speed) {
                notice="SET RPM"; until=now+900;
            }
            ui.runButton(button);
        } else if(click==Button::Hold && ui.state==Stopped && ui.menu==Home && ui.field==Presets) {
            if(!strcmp(lab::status(),"online")) code.begin(0,now,esp_random());
            if(!code.active() || !lab::submitCode(code.digits,now)) {
                code.clear(); notice="OFFLINE"; until=now+1500;
            }
        } else if(click==Button::Hold) ui.reset();
        else if(click==Button::Click) ui.press();
        else allowTurn=!push.down;
        // Bound the work per pass and apply each detent in arrival order.
        if(drops!=droppedEdges) {
            drops=droppedEdges;
            xQueueReset(encoderEdges);
            encoder.sync(readEncoder());
            report=true;
        }
        uint8_t ab;
        for(int i=0;i<edgeCapacity && xQueueReceive(encoderEdges,&ab,0);++i) {
            int delta=encoder.update(ab);
            if(!delta) continue;
            detents+=delta;
            if(allowTurn) ui.turn(delta,now);
            input=true;
        }
        if(!allowTurn) encoder.sum=0;
        report=report || input;
        if(input || blocked) remote.changed();
        lab::Command command;
        // Each transport acknowledges its own sequence. A common revision
        // invalidates stale commands across physical, BLE and MQTT controls.
        bool localLink=direct::take(command);
        bool received=localLink || lab::take(command);
        if(received && command.action==lab::Operation::Reveal) {
            const bool busy=blocked || code.active() || input || push.down || start.down ||
                            low(cfg::push) || low(cfg::start) || strcmp(lab::status(),"online");
            if(!localLink && lab::canReveal(ui,command,remote,lastReveal,now,busy)) {
                lastReveal=command.seq;
                code.begin(0,now,esp_random(),lastReveal);
                if(!lab::submitCode(code.digits,now,lastReveal)) code.clear();
                redraw=0;
            }
            received=false;
        }
        lab::Remote &source=localLink?nearby:remote;
        source.revision=remote.revision;
        bool accepted=false;
        if(received && !blocked) {
            accepted=source.apply(ui,command,now,(code.active() && !code.request) || input || low(cfg::start) || low(cfg::push) ||
                                  push.down || start.down);
            remote.revision=source.revision;
            if(accepted) {
                // A public pairing request never locks out a paired operator.
                if(code.request) {
                    lab::submitCode("cancel",now,code.request);
                    code.clear();
                }
                if(command.action==lab::Operation::Stop || command.action==lab::Operation::Load) {
                    start.requireRelease();
                    push.requireRelease();
                }
                notice="REMOTE"; until=now+1200;
            }
            input=report=true;
        }
        online=ready;
        drive(now,blocked);
        if(ui.pendingSave>=0) {
            bool saved=saveSlot();
            if(accepted && !saved) source.result="storage";
            notice=saved?"SAVED":"SAVE ERROR"; until=now+1200;
        }
        bool ok;
        if(autosave.writing && xQueueReceive(saveResults,&ok,0)) {
            autosave.complete(ok);
            if(!ok) { notice="SAVE ERROR"; until=now+1200; }
            report=true;
        }
        if(storageOK && autosave.begin(now,ui.value))
            xQueueOverwrite(saveRequests,&autosave.pending);
        const State observed=ui.observed();
        const bool transition=previous!=observed;
        if(transition && previous==Stopped && observed==Playing) ++runNumber;
        if(transition) { report=true; redraw=0; }
        if(previous==Slowing && observed!=Slowing) remote.changed();
        previous=observed;
        const bool sample=transition || received || now>=nextSample;
        if(temperatures && (report || sample || now>=redraw)) xQueueReceive(temperatures,&temperature,0);
        int presets=0;
        if(report || sample) for(bool used:ui.used) presets+=used;
        if(sample) {
            lab::Sample snapshot{now,ui.runtime,ui.elapsed,runNumber,pulses,observed,ui.value,
                                 temperature.at(now),presets,ready,storageOK};
            snapshot.driveSpeed=ui.driveSpeed;
            snapshot.panel={remote.revision,remote.ack,remote.result};
            for(int i=0;i<cfg::presetCount;++i) {
                snapshot.panel.slots[i]=ui.slots[i];
                snapshot.panel.occupied[i]=ui.used[i];
            }
            lab::offer(snapshot);
            snapshot.panel.ack=nearby.ack;
            snapshot.panel.result=nearby.result;
            direct::offer(snapshot);
            nextSample=now+1000;
        }
        if(report) {
            bool setting=ui.edit && ui.field==Time;
            int seconds=setting?ui.draft:ui.value.seconds?ui.left():int(ui.runtime/1000);
            Report r{now,ticks,pulses,ready?display.address:0,
                     enableStatus(),gpio_get_level(STEP),gpio_get_level(DIR),
                     detents,encoder.invalid,drops,low(cfg::push),low(cfg::start),observed,ui.field,ui.edit,
                     ui.value.speed,seconds,presets,temperature.at(now),ui.driveSpeed,
                     autosave.restored,autosave.writes,now<until?notice:nullptr};
            xQueueOverwrite(reports,&r);
            reportAt=now+(observed==Playing||observed==Slowing?1000:2000);
        }
        if(input || now>=redraw) {
            if(code.active()) frame.renderCode(code,now);
            else frame.render(ui,now<until?notice:nullptr,temperature.at(now),connection(lab::status()));
            xQueueOverwrite(frames,&frame);
            redraw=now+60;
        }
        vTaskDelay(1);
    }
}
