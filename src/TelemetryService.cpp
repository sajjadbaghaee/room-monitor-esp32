#include "TelemetryService.h"

#include <Arduino.h>
#include <cmath>

#include "AppConfig.h"
#include "AppState.h"
#include "BsecSensorIds.h"
#include "QueryManager.h"
#include "MqttManager.h"
#include "WiFiManager.h"

namespace
{
String jsonEscape(const String &input)
{
    String output;
    output.reserve(input.length() + 8);

    for (size_t i = 0; i < input.length(); ++i)
    {
        const char c = input[i];
        switch (c)
        {
        case '\\':
            output += "\\\\";
            break;
        case '"':
            output += "\\\"";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            output += c;
            break;
        }
    }

    return output;
}

void appendRecord(
    String &json,
    bool &first,
    const char *sensorType,
    const char *sensorId,
    const String &value)
{
    if (!first)
    {
        json += ',';
    }
    first = false;

    json += "{\"nodeId\":\"";
    json += jsonEscape(settings.nodeId);
    json += "\",\"sensorType\":\"";
    json += sensorType;
    json += "\",\"sensorId\":\"";
    json += jsonEscape(String(sensorId));
    json += "\",\"value\":\"";
    json += jsonEscape(value);
    json += "\"}";
}

String makeSingleRecordPayload(
    const char *sensorType,
    const char *sensorId,
    const String &value)
{
    String payload;
    payload.reserve(240);
    payload = "{\"dataType\":\"SensorData\",\"data\":[";

    bool first = true;
    appendRecord(payload, first, sensorType, sensorId, value);
    payload += "]}";
    return payload;
}

void queueSensor(
    const char *sensorType,
    const char *sensorId,
    float value,
    uint8_t decimals)
{
    MqttManager::enqueue(
        makeSingleRecordPayload(
            sensorType,
            sensorId,
            String(value, static_cast<unsigned int>(decimals))));
}

// Registered backend IDs identify the BSEC measurement. All new records
// use Message; legacy records retain their previous sensor types and IDs.
void appendExplicitRecord(String &json, bool &first, const char *sensorId, const String &value)
{
    appendRecord(json, first, "Message", sensorId, value);
}

void appendExplicitFloat(
    String &payload, bool &first, const char *sensorId,
    float value, uint8_t decimals)
{
    if (std::isfinite(value))
    {
        appendExplicitRecord(payload, first, sensorId,
                             String(value, static_cast<unsigned int>(decimals)));
    }
}

void appendExplicitStatus(String &payload, bool &first, const char *sensorId, uint8_t value)
{
    appendExplicitRecord(payload, first, sensorId, String(value));
}

void appendQuotedValue(String &payload, bool &first, const String &value)
{
    if (!first)
    {
        payload += ',';
    }
    first = false;
    payload += '"';
    payload += jsonEscape(value);
    payload += '"';
}

void syncDeadbandReferences()
{
    const SensorReadings &s = appState.sensors;
    LastSentReadings &last = appState.lastSent;

    if (std::isfinite(s.temperature)) last.temperature = s.temperature;
    if (std::isfinite(s.humidity)) last.humidity = s.humidity;
    if (std::isfinite(s.pressure)) last.pressure = s.pressure;
    if (std::isfinite(s.iaq)) last.iaq = s.iaq;
    if (std::isfinite(s.co2)) last.co2 = s.co2;
    if (std::isfinite(s.voc)) last.voc = s.voc;
    if (std::isfinite(s.sound)) last.sound = s.sound;
    if (std::isfinite(s.light)) last.light = s.light;
    if (s.bsecValid)
    {
        last.iaqAccuracy = s.iaqAccuracy;
        if (s.stabilizationStatusValid) last.stabilizationStatus = s.stabilizationStatus;
        if (s.runInStatusValid) last.runInStatus = s.runInStatus;
    }
}

bool shouldSend(float value, float &lastSent, float deadband)
{
    if (!std::isfinite(value))
    {
        return false;
    }

    deadband = max(0.0f, deadband);

    if (std::isnan(lastSent) || std::fabs(value - lastSent) >= deadband)
    {
        lastSent = value;
        return true;
    }

    return false;
}

void sendLegacyAndExplicitIfChanged(
    String &explicitPayload, bool &explicitFirst,
    const char *legacyType, const char *legacyId,
    const char *explicitId, float value, float &lastSent,
    float deadband, uint8_t decimals)
{
    if (appState.network.wifiConnected && shouldSend(value, lastSent, deadband))
    {
        // Identical legacy MQTT envelope and ID as before the BSEC update.
        queueSensor(legacyType, legacyId, value, decimals);
        appendExplicitRecord(explicitPayload, explicitFirst, explicitId,
                             String(value, static_cast<unsigned int>(decimals)));
    }
}

void appendStatusIfChanged(
    String &explicitPayload, bool &explicitFirst,
    const char *sensorId, uint8_t value, int16_t &lastSent)
{
    if (!appState.network.wifiConnected || lastSent == static_cast<int16_t>(value)) return;
    appendExplicitStatus(explicitPayload, explicitFirst, sensorId, value);
    lastSent = value;
}

void sendIfChanged(
    const char *sensorType,
    const char *sensorId,
    float value,
    float &lastSent,
    float deadband,
    uint8_t decimals)
{
    if (!appState.network.wifiConnected)
    {
        return;
    }

    if (shouldSend(value, lastSent, deadband))
    {
        queueSensor(sensorType, sensorId, value, decimals);
    }
}
} // namespace

void TelemetryService::queuePing()
{
    MqttManager::enqueue(
        makeSingleRecordPayload("Ping", settings.idPing.c_str(), "LIVE"));
}

void TelemetryService::queueAlive()
{
    MqttManager::enqueue(
        makeSingleRecordPayload("Message", settings.idAlive.c_str(), "I am Alive"));
}

void TelemetryService::queueDeviceInfo()
{
    WiFiManager::refreshIp();

    String payload;
    payload.reserve(650);
    payload = "{\"dataType\":\"SensorData\",\"data\":[";

    bool first = true;
    appendRecord(payload, first, "Message", settings.idIp.c_str(), appState.network.ip);
    appendRecord(payload, first, "Message", settings.idMac.c_str(), appState.network.mac);
    appendRecord(payload, first, "Message", settings.idAlive.c_str(), "I am Alive");
    appendRecord(payload, first, "Message", settings.idLocalAddress.c_str(), appState.network.localAddress);

    payload += "]}";
    MqttManager::enqueue(payload);
}

void TelemetryService::queueFullData()
{
    const SensorReadings &s = appState.sensors;
    if (!s.bsecValid)
    {
        return;
    }

    WiFiManager::refreshIp();

    String payload;
    payload.reserve(1900);
    payload = "{\"dataType\":\"SensorData\",\"data\":[";

    bool first = true;
    appendRecord(payload, first, "Temperature", settings.idTemperature.c_str(), String(s.temperature, 2));
    appendRecord(payload, first, "Humidity", settings.idHumidity.c_str(), String(s.humidity, 2));
    appendRecord(payload, first, "CO2", settings.idCo2.c_str(), String(s.co2, 2));

    // Existing backend compatibility: AirQuality carries BSEC breath VOC equivalent.
    appendRecord(payload, first, "AirQuality", settings.idAirQuality.c_str(), String(s.voc, 2));

    if (std::isfinite(s.light))
        appendRecord(payload, first, "Light", settings.idLight.c_str(), String(s.light, 0));

    // Existing backend compatibility: Gas carries BSEC IAQ.
    appendRecord(payload, first, "Gas", settings.idGas.c_str(), String(s.iaq, 2));

    appendRecord(payload, first, "Pressure", settings.idPressure.c_str(), String(s.pressure, 2));
    if (std::isfinite(s.sound))
        appendRecord(payload, first, "Sound", settings.idSound.c_str(), String(s.sound, 0));
    appendRecord(payload, first, "Message", settings.idIp.c_str(), appState.network.ip);
    appendRecord(payload, first, "Message", settings.idMac.c_str(), appState.network.mac);
    appendRecord(payload, first, "Message", settings.idAlive.c_str(), "I am Alive");
    appendRecord(payload, first, "Message", settings.idLocalAddress.c_str(), appState.network.localAddress);

    payload += "]}";
    // Preserve the original envelope; omit invalid sound/light records.
    MqttManager::enqueue(payload);

    // New BSEC Message records go into a separate envelope to preserve
    // legacy full-data ingestion if the backend rejects an unregistered ID.
    String bsecPayload;
    bsecPayload.reserve(1450);
    bsecPayload = "{\"dataType\":\"SensorData\",\"data\":[";
    bool bsecFirst = true;
    appendExplicitFloat(bsecPayload, bsecFirst, BsecSensorIds::IAQ, s.iaq, 2);
    appendExplicitFloat(bsecPayload, bsecFirst, BsecSensorIds::BreathVOC, s.voc, 2);
    appendExplicitFloat(bsecPayload, bsecFirst, BsecSensorIds::EstimatedCO2, s.co2, 2);
    // Volatile raw resistance and gas percentage are periodic-only to limit
    // MQTT traffic. Invalid/non-finite values are omitted, never serialized.
    if (std::isfinite(s.gasResistance) && s.gasResistance > 0.0f)
        appendExplicitFloat(bsecPayload, bsecFirst, BsecSensorIds::GasResistance, s.gasResistance, 2);
    appendExplicitFloat(bsecPayload, bsecFirst, BsecSensorIds::GasPercentage, s.gasPercentage, 2);
    appendExplicitStatus(bsecPayload, bsecFirst, BsecSensorIds::IAQAccuracy, s.iaqAccuracy);
    if (s.stabilizationStatusValid)
        appendExplicitStatus(bsecPayload, bsecFirst, BsecSensorIds::StabilizationStatus, s.stabilizationStatus);
    if (s.runInStatusValid)
        appendExplicitStatus(bsecPayload, bsecFirst, BsecSensorIds::RunInStatus, s.runInStatus);
    if (!bsecFirst)
    {
        bsecPayload += "]}";
        MqttManager::enqueue(bsecPayload);
    }
    syncDeadbandReferences();
}

void TelemetryService::queueConfiguration()
{
    String payload;
    payload.reserve(700);

    payload = "{\"dataType\":\"Configuration\",\"data\":[{\"nodeId\":\"";
    payload += jsonEscape(settings.nodeId);
    payload += "\",\"value\":[";

    bool first = true;
    appendQuotedValue(payload, first, "Rate" + String(settings.sendIntervalSec));
    appendQuotedValue(payload, first, "IamA" + String(settings.aliveIntervalSec));

    appendQuotedValue(payload, first, "Ofte" + String(settings.temperatureOffset));
    appendQuotedValue(payload, first, "Ofhu" + String(settings.humidityOffset));
    appendQuotedValue(payload, first, "Ofco" + String(settings.co2Offset));
    appendQuotedValue(payload, first, "Ofvo" + String(settings.vocOffset));
    appendQuotedValue(payload, first, "Ofaq" + String(settings.iaqOffset));
    appendQuotedValue(payload, first, "Ofap" + String(settings.pressureOffset));
    appendQuotedValue(payload, first, "Ofli" + String(settings.lightOffset));
    appendQuotedValue(payload, first, "Ofso" + String(settings.soundOffset));

    appendQuotedValue(payload, first, "Dfte" + String(settings.dbTemperature));
    appendQuotedValue(payload, first, "Dfhu" + String(settings.dbHumidity));
    appendQuotedValue(payload, first, "Dfco" + String(settings.dbCo2));
    appendQuotedValue(payload, first, "Dfvo" + String(settings.dbVoc));
    appendQuotedValue(payload, first, "Dfaq" + String(settings.dbIaq));
    appendQuotedValue(payload, first, "Dfap" + String(settings.dbPressure));
    appendQuotedValue(payload, first, "Dfli" + String(settings.dbLight));
    appendQuotedValue(payload, first, "Dfso" + String(settings.dbSound));

    payload += "]}]}";
    MqttManager::enqueue(payload);
}

void TelemetryService::processDeadbands()
{
    const SensorReadings &s = appState.sensors;
    LastSentReadings &last = appState.lastSent;

    if (s.bsecValid)
    {
        String explicitPayload;
        explicitPayload.reserve(800);
        explicitPayload = "{\"dataType\":\"SensorData\",\"data\":[";
        bool explicitFirst = true;

        sendIfChanged("Temperature", settings.idTemperature.c_str(), s.temperature, last.temperature, settings.dbTemperature, 2);
        sendIfChanged("Humidity", settings.idHumidity.c_str(), s.humidity, last.humidity, settings.dbHumidity, 2);
        sendIfChanged("Pressure", settings.idPressure.c_str(), s.pressure, last.pressure, settings.dbPressure, 2);

        // LEGACY compatibility: AirQuality == BSEC breath VOC equivalent.
        sendLegacyAndExplicitIfChanged(explicitPayload, explicitFirst,
                                      "AirQuality", settings.idAirQuality.c_str(),
                                      BsecSensorIds::BreathVOC, s.voc, last.voc, settings.dbVoc, 2);
        // LEGACY compatibility: Gas == BSEC IAQ index.
        sendLegacyAndExplicitIfChanged(explicitPayload, explicitFirst,
                                      "Gas", settings.idGas.c_str(),
                                      BsecSensorIds::IAQ, s.iaq, last.iaq, settings.dbIaq, 2);
        // LEGACY compatibility: CO2 == virtual BSEC CO2 equivalent (not NDIR).
        sendLegacyAndExplicitIfChanged(explicitPayload, explicitFirst,
                                      "CO2", settings.idCo2.c_str(),
                                      BsecSensorIds::EstimatedCO2, s.co2, last.co2, settings.dbCo2, 2);

        // Status changes are event-driven; the periodic full payload repeats
        // each valid status even when it has not changed.
        appendStatusIfChanged(explicitPayload, explicitFirst,
                              BsecSensorIds::IAQAccuracy, s.iaqAccuracy, last.iaqAccuracy);
        if (s.stabilizationStatusValid)
            appendStatusIfChanged(explicitPayload, explicitFirst,
                                  BsecSensorIds::StabilizationStatus, s.stabilizationStatus, last.stabilizationStatus);
        if (s.runInStatusValid)
            appendStatusIfChanged(explicitPayload, explicitFirst,
                                  BsecSensorIds::RunInStatus, s.runInStatus, last.runInStatus);
        if (!explicitFirst)
        {
            explicitPayload += "]}";
            MqttManager::enqueue(explicitPayload);
        }
    }

    // One failed auxiliary sensor must not suppress the other.
    if (!std::isfinite(s.sound)) last.sound = NAN;
    if (!std::isfinite(s.light)) last.light = NAN;
    sendIfChanged("Sound", settings.idSound.c_str(), s.sound, last.sound, settings.dbSound, 0);
    sendIfChanged("Light", settings.idLight.c_str(), s.light, last.light, settings.dbLight, 0);
}

// Queries do not update deadband references or periodic timers.
void TelemetryService::queueQuery(uint16_t mask)
{
    using namespace QueryManager;
    const auto &s=appState.sensors;
    String legacy="{\"dataType\":\"SensorData\",\"data\":[";
    String explicitData=legacy;
    bool first=true, explicitFirst=true;
    const auto add=[&](uint16_t bit,const char *type,const String &id,float value,unsigned decimals){
        if ((mask&bit) && std::isfinite(value)) appendRecord(legacy,first,type,id.c_str(),String(value,decimals));
    };
    const auto b=[&](uint16_t bit,const char *id,float value){
        if (mask&bit) appendExplicitFloat(explicitData,explicitFirst,id,value,2);
    };
    const auto status=[&](uint16_t bit,const char *id,uint8_t value){
        if (mask&bit) appendExplicitStatus(explicitData,explicitFirst,id,value);
    };
    if (s.bsecValid) {
        add(Temperature,"Temperature",settings.idTemperature,s.temperature,2);
        add(Humidity,"Humidity",settings.idHumidity,s.humidity,2);
        add(Pressure,"Pressure",settings.idPressure,s.pressure,2);
        add(Gas,"Gas",settings.idGas,s.iaq,2);
        add(AirQualityLegacy,"AirQuality",settings.idAirQuality,s.voc,2);
        add(CO2,"CO2",settings.idCo2,s.co2,2);
        b(IAQ,BsecSensorIds::IAQ,s.iaq);
        b(BreathVOC,BsecSensorIds::BreathVOC,s.voc);
        b(EstimatedCO2,BsecSensorIds::EstimatedCO2,s.co2);
        if (s.gasResistance>0) b(GasResistance,BsecSensorIds::GasResistance,s.gasResistance);
        b(GasPercentage,BsecSensorIds::GasPercentage,s.gasPercentage);
        status(IAQAccuracy,BsecSensorIds::IAQAccuracy,s.iaqAccuracy);
        if(s.stabilizationStatusValid) status(StabilizationStatus,BsecSensorIds::StabilizationStatus,s.stabilizationStatus);
        if(s.runInStatusValid) status(RunInStatus,BsecSensorIds::RunInStatus,s.runInStatus);
    }
    add(Light,"Light",settings.idLight,s.light,0);
    add(Sound,"Sound",settings.idSound,s.sound,0);
    if (!first) {legacy+="]}";MqttManager::enqueue(legacy);}
    if (!explicitFirst) {explicitData+="]}";MqttManager::enqueue(explicitData);}
}
