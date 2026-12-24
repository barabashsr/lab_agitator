#pragma once
namespace cfg {
constexpr int sda=0, scl=1, step=3, dir=4, enable=5;
constexpr int encA=6, encB=7, push=10;
#ifdef AGITATOR_DEVKIT
constexpr int start=18;
#else
constexpr int start=20;
#endif
constexpr bool cwHigh=true, enableLow=true;
constexpr int edgesPerClick=4, encoderSign=1;
constexpr int stepsPerRev=200, microsteps=16;
constexpr int maxSpeed=999; // tenths of RPM
constexpr int tickHz=20000, rampMsPerTenth=5;
constexpr int columnOffset=0;
static_assert(maxSpeed<=999 && maxSpeed*stepsPerRev*microsteps*2 < 600*tickHz,
              "Reduce the maximum speed or microstepping");
}
