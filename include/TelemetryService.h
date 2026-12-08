#pragma once
#include <stdint.h>

namespace TelemetryService
{
void queuePing();
void queueAlive();
void queueDeviceInfo();
void queueFullData();
void queueConfiguration();
void processDeadbands();
void queueQuery(uint16_t mask);
} // namespace TelemetryService
