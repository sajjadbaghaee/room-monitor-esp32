#pragma once
#include <Arduino.h>
namespace DiagnosticsManager {extern bool lastBsecHealthy;extern uint8_t lastAccuracy;void recordBsecSample(bool,int,int,uint8_t);void recordSoundSample(bool success, uint32_t averageMv, uint32_t minMv, uint32_t maxMv, int offset);void recordLightSample(bool);}
