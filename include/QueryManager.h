#pragma once
#include <stdint.h>
// One bit per measurement; aliases are separately selectable.
namespace QueryManager {
enum : uint16_t {
 Temperature=1u<<0, Humidity=1u<<1, Pressure=1u<<2, Light=1u<<3, Sound=1u<<4,
 IAQ=1u<<5, BreathVOC=1u<<6, EstimatedCO2=1u<<7, GasResistance=1u<<8,
 GasPercentage=1u<<9, IAQAccuracy=1u<<10, StabilizationStatus=1u<<11, RunInStatus=1u<<12,
 Gas=1u<<13, AirQualityLegacy=1u<<14, CO2=1u<<15,
 All=0xffffu, Auxiliary=Light|Sound, BSEC=All & ~Auxiliary,
 AirQuality=IAQ|BreathVOC|EstimatedCO2, Diagnostics=IAQAccuracy|StabilizationStatus|RunInStatus,
 Comfort=Temperature|Humidity|Light|Sound
};
uint16_t parse(const char *selectors);
void submit(const char *selectors, bool fresh);
void service();
}
