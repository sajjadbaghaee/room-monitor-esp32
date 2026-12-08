#include "QueryManager.h"
#include <Arduino.h>
#include <cstring>
#include "AppState.h"
#include "TelemetryService.h"
#include "freertos/FreeRTOS.h"
namespace QueryManager {
namespace {
struct Selector { const char *name; uint16_t mask; };
const Selector selectors[] = {
 {"Temperature",Temperature},{"Humidity",Humidity},{"Pressure",Pressure},
 {"Light",Light},{"Sound",Sound},{"IAQ",IAQ},{"BreathVOC",BreathVOC},
 {"EstimatedCO2",EstimatedCO2},{"GasResistance",GasResistance},{"GasPercentage",GasPercentage},
 {"IAQAccuracy",IAQAccuracy},{"StabilizationStatus",StabilizationStatus},{"RunInStatus",RunInStatus},
 {"Gas",Gas},{"AirQualityLegacy",AirQualityLegacy},{"CO2",CO2},
 {"All",All},{"Comfort",Comfort},{"AirQuality",AirQuality},{"BSEC",BSEC},{"Diagnostics",Diagnostics}
};
struct Request { uint16_t mask; bool fresh; uint32_t received; };
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Request pending{};
bool busy=false, everAccepted=false;
uint32_t lastAccepted=0;
constexpr uint32_t minInterval=1000, timeout=25000;
// Only the sensor task accesses active state and readings.
Request active{};
}
uint16_t parse(const char *p) {
 if (!p || *p++ != ':') return 0;
 uint16_t result=0;
 while (*p) {
  const char *end=strchr(p, ',');
  if (!end) end=p+strlen(p);
  const char *a=p, *b=end;
  while (a<b && (*a==' ' || *a=='\t')) ++a;
  while (b>a && (b[-1]==' ' || b[-1]=='\t')) --b;
  uint16_t bit=0;
  for (const auto &s:selectors) if (strlen(s.name)==static_cast<size_t>(b-a) && !strncmp(a,s.name,b-a)) {bit=s.mask;break;}
  if (!bit) return 0;
  result |= bit;
  if (!*end) return result;
  p=end+1;
 }
 return 0;
}
void submit(const char *text, bool fresh) {
 const uint16_t mask=parse(text);
 if (!mask) {Serial.println("Query rejected: invalid selector");return;}
 const uint32_t now=millis();
 bool accepted=false;
 portENTER_CRITICAL(&lock);
 if (!busy && (!everAccepted || uint32_t(now-lastAccepted)>=minInterval)) {
  pending={mask,fresh,now}; busy=true; everAccepted=true; lastAccepted=now; accepted=true;
 }
 portEXIT_CRITICAL(&lock);
 if (!accepted) Serial.println("Query rejected: busy/rate limit");
}
void service() {
 if (!active.mask) {
  portENTER_CRITICAL(&lock); active=pending; pending.mask=0; portEXIT_CRITICAL(&lock);
  if (!active.mask) return;
 }
 const auto &s=appState.sensors;
 const uint32_t now=millis();
 // Fresh means acquisition STARTED strictly after receipt, including wraparound.
 const auto newer=[&](uint32_t t){return int32_t(t-active.received)>0;};
 const bool bsecReady=s.bsecValid && uint32_t(now-s.bsecSampleMs)<=Config::BSEC_STALE_AFTER_MS && (!active.fresh || newer(s.bsecStartMs));
 const bool auxReady=s.auxSampled && uint32_t(now-s.auxSampleMs)<=Config::SOUND_LIGHT_STALE_AFTER_MS && (!active.fresh || newer(s.auxStartMs));
 const bool expired=uint32_t(now-active.received)>=timeout;
 if (active.fresh && !expired && (((active.mask&BSEC)&&!bsecReady)||((active.mask&Auxiliary)&&!auxReady))) return;
 uint16_t mask=active.mask;
 if (!bsecReady) mask &= ~BSEC;
 if (!auxReady) mask &= ~Auxiliary;
 if (mask && appState.network.mqttConnected) TelemetryService::queueQuery(mask);
 else Serial.println("Query: no valid measurements or disconnected");
 if (mask!=active.mask) Serial.println("Query: incomplete response");
 active.mask=0;
 portENTER_CRITICAL(&lock); busy=false; portEXIT_CRITICAL(&lock);
}
}
