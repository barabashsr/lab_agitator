#include "display.hpp"
#include "motion.hpp"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <atomic>

namespace {
constexpr auto pin(int n) {return static_cast<gpio_num_t>(n);}
constexpr auto EN=pin(cfg::enable), DIR=pin(cfg::dir), STEP=pin(cfg::step);
constexpr auto TAG="agitator";
QueueHandle_t frames;
std::atomic<bool> online{false};
nvs_handle_t store;
bool storageOK=false;
Controller ui;
Motion motion;
Pulse pulse;
volatile uint32_t rate=0;
volatile int heartbeat=0;
volatile bool expired=false;

bool IRAM_ATTR onTick(gptimer_handle_t,const gptimer_alarm_event_data_t*,void*) {
    if(heartbeat) heartbeat=heartbeat-1;
    if(!heartbeat && rate) {
        rate=0;
        gpio_set_level(EN,cfg::enableLow);
        expired=true;
    }
    gpio_set_level(STEP,pulse.tick(rate));
    return false;
}

void motorInit() {
    gpio_set_level(EN,cfg::enableLow);
    gpio_config_t outputs={};
    outputs.pin_bit_mask=(1ULL<<EN)|(1ULL<<DIR)|(1ULL<<STEP);
    outputs.mode=GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&outputs));
    gpio_set_level(STEP,0);
    gpio_set_level(DIR,cfg::cwHigh);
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

void drive(int target,int64_t now) {
    static int direction=0;
    static int64_t ready=0;
    int speed=motion.update(target,now);
    int sign=(speed>0)-(speed<0);
    heartbeat=cfg::tickHz/4;
    if(!sign) {
        rate=0;
        gpio_set_level(EN,cfg::enableLow);
        direction=0;
    } else if(direction!=sign) {
        rate=0;
        gpio_set_level(DIR,(sign>0)==cfg::cwHigh);
        gpio_set_level(EN,!cfg::enableLow);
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
            online.store(ok);
        }
        online.store(false);
        ESP_ERROR_CHECK(i2c_master_bus_rm_device(oled));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void loadSlots() {
    storageOK=nvs_flash_init()==ESP_OK && nvs_open("agitator",NVS_READWRITE,&store)==ESP_OK;
    if(!storageOK) {ESP_LOGE(TAG,"NVS unavailable");return;}
    for(int i=0;i<5;i++) {
        char key[]={'p',char('1'+i),0};
        size_t size=sizeof(Setting);
        ui.used[i]=nvs_get_blob(store,key,&ui.slots[i],&size)==ESP_OK &&
                   size==sizeof(Setting) && ui.slots[i].valid();
    }
}
bool saveSlot() {
    int i=ui.pendingSave;
    ui.pendingSave=-1;
    char key[]={'p',char('1'+i),0};
    if(!storageOK || nvs_set_blob(store,key,&ui.value,sizeof(Setting))!=ESP_OK ||
       nvs_commit(store)!=ESP_OK) return false;
    ui.used[i]=true;
    ui.slots[i]=ui.value;
    return true;
}
bool low(int n) {return !gpio_get_level(pin(n));}
int readEncoder() {return (low(cfg::encA)<<1)|low(cfg::encB);}
}

extern "C" void app_main() {
    motorInit();
    gpio_config_t inputs={};
    for(int p:{cfg::encA,cfg::encB,cfg::push,cfg::start}) inputs.pin_bit_mask|=1ULL<<p;
    inputs.mode=GPIO_MODE_INPUT;
    inputs.pull_up_en=GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&inputs));
    loadSlots();
    frames=xQueueCreate(1,sizeof(Frame));
    configASSERT(frames);
    BaseType_t created=xTaskCreate(displayTask,"oled",4096,nullptr,2,nullptr);
    ESP_ERROR_CHECK(created==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    vTaskPrioritySet(nullptr,5);
    Encoder encoder{readEncoder()};
    Button start,push;
    static Frame frame;
    int64_t last=esp_timer_get_time()/1000, redraw=0, until=0;
    const char *notice=nullptr;
    for(;;) {
        int64_t now=esp_timer_get_time()/1000;
        bool ended=ui.advance(now-last);
        last=now;
        auto button=start.update(low(cfg::start),now);
        auto click=push.update(low(cfg::push),now);
        int delta=encoder.update(readEncoder());
        if(!online.load() || expired || ended) {
            ui.stop();
            start.requireRelease();
            push.requireRelease();
            encoder.sum=0;
            expired=false;
        } else if(button==Button::Down) {
            push.requireRelease();
            bool starting=ui.state==Stopped && ui.menu==Home;
            ui.startStop();
            if(starting && !ui.value.speed) {notice="SET RPM"; until=now+900;}
        } else if(click==Button::Hold) ui.reset();
        else if(click==Button::Click) ui.press();
        else if(delta && !push.down) ui.turn(delta,now);
        drive(ui.target(),now);
        if(ui.pendingSave>=0) {
            notice=saveSlot()?"SAVED":"SAVE ERROR"; until=now+1200;
        }
        if(now>=redraw) {
            frame.render(ui,now<until?notice:nullptr);
            xQueueOverwrite(frames,&frame);
            redraw=now+60;
        }
        vTaskDelay(1);
    }
}
