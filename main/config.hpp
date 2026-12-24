#pragma once
namespace cfg {
#ifdef AGITATOR_DEVKIT
// Preserve the separate DevKitM-1 harness.
constexpr int sda=0, scl=1, step=3, dir=4, enable=5;
constexpr int encA=6, encB=7, push=10, start=18;
constexpr int oneWire=-1; // GPIO20 is connected to the serial bridge
constexpr int edgesPerClick=4;
#else
// SuperMini: tie A4988 EN directly to logic ground. GPIO2 stays unused.
constexpr int sda=0, scl=1;
constexpr int enable=-1, step=3, dir=4;
// Opposite header: encoder CLK, DT, SW and separate Start/Stop.
constexpr int encA=5, encB=6, push=7, start=10;
constexpr int oneWire=20; // DS18B20 DQ, external 4.7 kΩ to 3V3
constexpr int edgesPerClick=2; // two detents per quadrature cycle on this encoder
#endif
constexpr bool cwHigh=true, enableLow=true;
constexpr bool switchedEnable=enable>=0;
constexpr int encoderSign=1;
// Keep the original NVS names across upgrades. The last menu item is BACK.
constexpr const char *presetKeys[]={"p1","p2","p3","p4","p5","p6","p7","p8","p9","p10"};
constexpr int presetCount=sizeof(presetKeys)/sizeof(presetKeys[0]);
constexpr int stepsPerRev=200, microsteps=16;
constexpr int maxSpeed=999; // tenths of RPM
constexpr int tickHz=20000, rampMsPerTenth=5;
constexpr int columnOffset=0;
static_assert(maxSpeed<=999 && maxSpeed*stepsPerRev*microsteps*2 < 600*tickHz,
              "Reduce the maximum speed or microstepping");
}
