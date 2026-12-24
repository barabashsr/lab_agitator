#pragma once
namespace cfg {
#ifdef AGITATOR_DEVKIT
// Preserve the separate DevKitM-1 harness.
constexpr int sda=0, scl=1, step=3, dir=4, enable=5;
constexpr int encA=6, encB=7, push=10, start=18;
#else
// SuperMini GPIO0–4 header: OLED and A4988. Pull EN up to 3V3 at reset.
constexpr int sda=0, scl=1;
constexpr int enable=2, step=3, dir=4;
// Opposite header: encoder CLK, DT, SW and separate Start/Stop.
constexpr int encA=5, encB=6, push=7, start=10;
#endif
constexpr bool cwHigh=true, enableLow=true;
static_assert(enable!=2 || enableLow, "GPIO2 must be pulled high at boot");
constexpr int edgesPerClick=4, encoderSign=1;
constexpr int stepsPerRev=200, microsteps=16;
constexpr int maxSpeed=999; // tenths of RPM
constexpr int tickHz=20000, rampMsPerTenth=5;
constexpr int columnOffset=0;
static_assert(maxSpeed<=999 && maxSpeed*stepsPerRev*microsteps*2 < 600*tickHz,
              "Reduce the maximum speed or microstepping");
}
