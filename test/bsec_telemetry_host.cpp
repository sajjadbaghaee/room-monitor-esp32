#include <Arduino.h>
#include <bsec.h>
#include <BH1750.h>
#include <AppState.h>
#include <SensorManager.h>
#include <TelemetryService.h>
#include <QueryManager.h>
#include <MqttManager.h>
#include <DiagnosticsManager.h>
#include <cassert>
#include <iostream>
#include <limits>
#include <vector>

AppSettings settings;
AppState appState;
namespace MqttManager {std::vector<std::string> messages;void enqueue(const String &s) {messages.push_back(s.str());}}
namespace WiFiManager {void refreshIp() {}}
namespace DiagnosticsManager {
bool lastBsecHealthy=false;uint8_t lastAccuracy=0;
void recordBsecSample(bool success,int,int,uint8_t accuracy) {lastBsecHealthy=success;lastAccuracy=accuracy;}
bool soundOk=false; uint32_t soundMv=0;
void recordSoundSample(bool valid,uint32_t avg,uint32_t min,uint32_t max,int) {soundOk=valid;soundMv=avg;assert(min<=avg && avg<=max);}
void recordLightSample(bool) {}
}
void emit(const char *label) {
    for (const auto &msg: MqttManager::messages) std::cout<<label<<'\t'<<msg<<'\n';
    MqttManager::messages.clear();
}
int main() {
    settings.nodeId="TestRoom";
    settings.idCo2="legacy-co2";
    settings.idAirQuality="legacy-aq";
    settings.idGas="legacy-gas";
    settings.temperatureOffset=1.0f;
    settings.iaqOffset=2.5f;
    settings.co2Offset=10.0f;
    settings.vocOffset=0.2f;
    appState.network.wifiConnected=true;
    appState.network.ip="127.0.0.1";
    SensorManager::begin();
    SensorManager::updateBsec();
    SensorManager::updateSoundAndLight();
    assert(appState.sensors.bsecValid);
    assert(appState.sensors.soundLightValid);
    assert(appState.sensors.iaq==104.0f);
    assert(appState.sensors.co2==770.0f);
    assert(std::fabs(appState.sensors.voc-1.7f)<0.00001f);
    assert(appState.sensors.iaqAccuracy==2);
    assert(appState.sensors.stabilizationStatusValid);
    assert(appState.sensors.runInStatusValid);
    assert(DiagnosticsManager::lastAccuracy==appState.sensors.iaqAccuracy);
    TelemetryService::queueFullData();
    emit("full");
    TelemetryService::processDeadbands();
    emit("unchanged");
    // A status change must be event-driven without refiring the IAQ/VOC/CO2 deadbands.
    bsecMock.iaqAccuracy=3;
    bsecMock.stabStatus=0.0f;
    bsecMock.runInStatus=1.0f;
    SensorManager::updateBsec();
    TelemetryService::processDeadbands();
    emit("status");
    TelemetryService::processDeadbands();
    emit("status-unchanged");
    // An IAQ value crossing the existing threshold must emit one paired payload.
    bsecMock.iaq=111.5f;
    SensorManager::updateBsec();
    TelemetryService::processDeadbands();
    emit("changed-iaq");
    // Invalid BSEC core value never enters MQTT.
    bsecMock.breathVocEquivalent=std::numeric_limits<float>::quiet_NaN();
    SensorManager::updateBsec();
    assert(!appState.sensors.bsecValid);
    TelemetryService::queueFullData();
    TelemetryService::processDeadbands();
    emit("invalid-core");
    // Invalid optional data is skipped without blocking valid core data.
    bsecMock.breathVocEquivalent=1.5f;
    bsecMock.gasResistance=std::numeric_limits<float>::quiet_NaN();
    bsecMock.gasPercentage=std::numeric_limits<float>::infinity();
    bsecMock.stabStatus=1.5f;
    bsecMock.runInStatus=std::numeric_limits<float>::quiet_NaN();
    SensorManager::updateBsec();
    assert(appState.sensors.bsecValid);
    assert(!appState.sensors.stabilizationStatusValid);
    assert(!appState.sensors.runInStatusValid);
    TelemetryService::queueFullData();
    emit("invalid-optional");
    // A failed BSEC run due to a negative status must invalidate previous data.
    bsecMock.newData=false;
    bsecMock.bsecStatus=-1;
    SensorManager::updateBsec();
    assert(!appState.sensors.bsecValid);
    assert(!DiagnosticsManager::lastBsecHealthy);
    TelemetryService::queueFullData();
    TelemetryService::processDeadbands();
    emit("bsec-error");
    // Idle BSEC run without error must not invalidate the latest valid sample.
    bsecMock.bsecStatus=0;
    bsecMock.newData=true;
    SensorManager::updateBsec();
    assert(appState.sensors.bsecValid);
    bsecMock.newData=false;
    SensorManager::updateBsec();
    assert(appState.sensors.bsecValid);
    // Out-of-range electrical values must not be inverted or published.
    mockSoundMv=3180; mockLight=200;
    SensorManager::updateSoundAndLight();
    assert(std::isnan(appState.sensors.sound) && !DiagnosticsManager::soundOk);
    assert(DiagnosticsManager::soundMv==3180);
    TelemetryService::processDeadbands(); emit("bad-sound-event");
    TelemetryService::queueFullData(); emit("bad-sound-full");
    mockSoundMv=180;
    SensorManager::updateSoundAndLight();
    assert(std::isnan(appState.sensors.sound));
    mockSoundMv=600; mockLight=NAN;
    SensorManager::updateSoundAndLight();
    assert(appState.sensors.sound==130.0f && DiagnosticsManager::soundOk);
    TelemetryService::processDeadbands(); emit("sound-recovery");
    mockSoundMv=2600;
    SensorManager::updateSoundAndLight();
    assert(appState.sensors.sound==30.0f);
    mockSoundMv=2300;
    SensorManager::updateSoundAndLight();
    assert(std::fabs(appState.sensors.sound-45.0f)<0.01f);
    mockSoundMv=1320;
    SensorManager::updateSoundAndLight();
    assert(std::fabs(appState.sensors.sound-94.0f)<0.01f);
    settings.soundOffset=10;
    SensorManager::updateSoundAndLight();
    assert(std::fabs(appState.sensors.sound-104.0f)<0.01f);
    mockSoundMv=600;
    SensorManager::updateSoundAndLight();
    assert(std::isnan(appState.sensors.sound));
    // Query tests run against the production parser, mailbox and serializer.
    using namespace QueryManager;
    assert(parse(":Temperature, IAQ,Temperature") == (Temperature|IAQ));
    assert(parse(":All")==All && parse(":Comfort")==Comfort);
    assert(parse(":BSEC")==BSEC && parse(":Diagnostics")==Diagnostics);
    assert(parse(":AirQuality")==AirQuality && parse(":AirQualityLegacy")==AirQualityLegacy);
    for (const char *bad : {"", "IAQ", ":", ":IAQ,", ":,IAQ", ":IAQ,,Sound", ":Unknown", ":iaq", ":All,Unknown"}) assert(!parse(bad));
    mockMillis=100000;
    bsecMock=BsecMockInput{}; mockSoundMv=2300; mockLight=200; settings.soundOffset=0;
    appState.network.mqttConnected=true;
    SensorManager::updateBsec(); SensorManager::updateSoundAndLight();
    TelemetryService::queueFullData(); MqttManager::messages.clear();
    // Cached mixed query uses two separate envelopes and existing UUIDs.
    submit(":IAQ,Sound,IAQ", false); service(); emit("query-mixed");
    TelemetryService::processDeadbands(); emit("query-no-deadband");
    submit(":All", false); service(); emit("query-rate-limited");
    mockMillis+=1000;
    submit(":All",false); service(); emit("query-all");
    mockMillis+=1000;
    submit(":Temperature",true); service(); emit("query-fresh-wait");
    submit(":Sound",false); // busy; must not overwrite active request
    bsecMock.temperature=27;
    mockMillis+=3000; SensorManager::updateBsec(); service(); emit("query-fresh-temp");
    TelemetryService::processDeadbands(); emit("query-event-preserved");
    mockMillis+=1000;
    submit(":IAQ,Light",true); service(); emit("query-group-wait");
    mockMillis+=3000; bsecMock.iaq=130; SensorManager::updateBsec(); service(); emit("query-group-bsec-only");
    mockMillis+=17000; mockLight=333; SensorManager::updateSoundAndLight(); service(); emit("query-fresh-group");
    mockMillis+=1000;
    submit(":IAQ,Sound",true); mockMillis+=3000; SensorManager::updateBsec(); service(); emit("query-timeout-wait");
    mockMillis+=22000; service(); emit("query-timeout-partial");
    mockMillis+=61000;
    submit(":All",false); service(); emit("query-stale");
    mockMillis+=1000; SensorManager::updateBsec(); mockSoundMv=3180; SensorManager::updateSoundAndLight();
    submit(":Sound,Light",false); service(); emit("query-invalid-sound");
    mockMillis+=1000; bsecMock.bsecStatus=-1; bsecMock.newData=false; SensorManager::updateBsec();
    submit(":IAQ",false); service(); emit("query-invalid-bsec");
    std::cout<<"done\t{}\n";
}
