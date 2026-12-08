#include "SensorManager.h"

#include <Arduino.h>
#include <BH1750.h>
#include <Wire.h>
#include <bsec.h>
#include <cmath>

#include "AppConfig.h"
#include "AppState.h"
#include "DiagnosticsManager.h"

namespace
{
Bsec iaqSensor;
BH1750 lightMeter;

// The Bosch Bsec wrapper exposes stabStatus/runInStatus as float signals.
// Store integral status codes only; do not round or invent interpretations.
bool decodeBsecStatus(float signal, uint8_t &out)
{
    if (!std::isfinite(signal) || signal < 0.0f || signal > 255.0f ||
        std::floor(signal) != signal)
    {
        return false;
    }
    out = static_cast<uint8_t>(signal);
    return true;
}

void checkIaqSensorStatus()
{
    if (iaqSensor.bsecStatus < BSEC_OK)
    {
        Serial.print("BSEC error: ");
        Serial.println(iaqSensor.bsecStatus);
    }
    else if (iaqSensor.bsecStatus > BSEC_OK)
    {
        Serial.print("BSEC warning: ");
        Serial.println(iaqSensor.bsecStatus);
    }

    if (iaqSensor.bme68xStatus < BME68X_OK)
    {
        Serial.print("BME68X error: ");
        Serial.println(iaqSensor.bme68xStatus);
    }
    else if (iaqSensor.bme68xStatus > BME68X_OK)
    {
        Serial.print("BME68X warning: ");
        Serial.println(iaqSensor.bme68xStatus);
    }
}

float readSoundDb()
{
    // Provisional inverted transfer function for this device, based on observed
    // response: 600..2600 mV maps to 130..30 dBA. Not the nominal SEN0232
    // transfer function; validate against a reference meter before production.
    // Reject out-of-range electrical signals rather than clamping them.
    uint32_t total = 0, minimum = UINT32_MAX, maximum = 0;
    for (uint16_t i = 0; i < Config::SOUND_SAMPLE_COUNT; ++i)
    {
        const uint32_t mv = analogReadMilliVolts(Config::SOUND_PIN);
        total += mv;
        if (mv < minimum) minimum = mv;
        if (mv > maximum) maximum = mv;
        delay(Config::SOUND_SAMPLE_DELAY_MS);
    }
    const float average = static_cast<float>(total) / Config::SOUND_SAMPLE_COUNT;
    const int offset = settings.soundOffset;
    const float db = ROOM_MONITOR_SOUND_INVERTED
        ? (160.0f - average * 0.05f + offset)
        : (average * 0.05f + offset);
    const bool valid = minimum >= Config::SOUND_MIN_MV &&
                       maximum <= Config::SOUND_MAX_MV &&
                       db >= 30.0f && db <= 130.0f;
    DiagnosticsManager::recordSoundSample(valid, static_cast<uint32_t>(average + 0.5f), minimum, maximum, offset);
    return valid ? db : NAN;
}
} // namespace

void SensorManager::begin()
{
    Wire.begin();

    // SEN0232 can output up to about 2.6 V.
    analogSetPinAttenuation(Config::SOUND_PIN, ADC_11db);

    lightMeter.begin();

    iaqSensor.begin(BME68X_I2C_ADDR_HIGH, Wire);
    checkIaqSensorStatus();

    bsec_virtual_sensor_t sensorList[] = {
        BSEC_OUTPUT_IAQ,
        BSEC_OUTPUT_STATIC_IAQ,
        BSEC_OUTPUT_CO2_EQUIVALENT,
        BSEC_OUTPUT_BREATH_VOC_EQUIVALENT,
        BSEC_OUTPUT_RAW_TEMPERATURE,
        BSEC_OUTPUT_RAW_PRESSURE,
        BSEC_OUTPUT_RAW_HUMIDITY,
        BSEC_OUTPUT_RAW_GAS,
        BSEC_OUTPUT_STABILIZATION_STATUS,
        BSEC_OUTPUT_RUN_IN_STATUS,
        BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE,
        BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY,
        BSEC_OUTPUT_GAS_PERCENTAGE};

    iaqSensor.updateSubscription(
        sensorList,
        sizeof(sensorList) / sizeof(sensorList[0]),
        BSEC_SAMPLE_RATE_LP);

    checkIaqSensorStatus();
}

void SensorManager::updateBsec()
{
    const uint32_t started = millis();
    if (!iaqSensor.run())
    {
        checkIaqSensorStatus();
        if (iaqSensor.bsecStatus < BSEC_OK || iaqSensor.bme68xStatus < BME68X_OK)
        {
            // A real BSEC/BME error invalidates the previous sample; a normal
            // run() == false (no scheduled output) does not.
            SensorReadings &s = appState.sensors;
            s.bsecValid = false;
            s.stabilizationStatusValid = false;
            s.runInStatusValid = false;
            s.iaqAccuracy = iaqSensor.iaqAccuracy;
            DiagnosticsManager::recordBsecSample(
                false,
                iaqSensor.bsecStatus,
                iaqSensor.bme68xStatus,
                s.iaqAccuracy);
        }
        return;
    }

    SensorReadings &s = appState.sensors;
    s.temperature = iaqSensor.temperature + settings.temperatureOffset;
    s.humidity = iaqSensor.humidity + settings.humidityOffset;
    s.iaq = iaqSensor.iaq + settings.iaqOffset;
    s.co2 = iaqSensor.co2Equivalent + settings.co2Offset;
    s.voc = iaqSensor.breathVocEquivalent + settings.vocOffset;

    // Raw gas resistance is a physical BME680 measurement in ohms. BSEC's
    // wrapper uses 0 for unpopulated outputs, so do not report 0 as resistance.
    s.gasResistance = (std::isfinite(iaqSensor.gasResistance) &&
                       iaqSensor.gasResistance > 0.0f)
                          ? iaqSensor.gasResistance : NAN;
    s.gasPercentage = iaqSensor.gasPercentage;
    s.iaqAccuracy = iaqSensor.iaqAccuracy;
    s.stabilizationStatusValid =
        decodeBsecStatus(iaqSensor.stabStatus, s.stabilizationStatus);
    s.runInStatusValid =
        decodeBsecStatus(iaqSensor.runInStatus, s.runInStatus);

    // BSEC pressure is Pa. Preserve the legacy Ofap scale (0.1 hPa/unit).
    s.pressure = (iaqSensor.pressure / 100.0f) + (settings.pressureOffset / 10.0f);

    s.bsecValid =
        iaqSensor.bsecStatus >= BSEC_OK &&
        iaqSensor.bme68xStatus >= BME68X_OK &&
        std::isfinite(s.temperature) &&
        std::isfinite(s.humidity) &&
        std::isfinite(s.iaq) &&
        std::isfinite(s.co2) &&
        std::isfinite(s.voc) &&
        std::isfinite(s.pressure);

    if (s.bsecValid) { s.bsecStartMs = started; s.bsecSampleMs = millis(); }
    DiagnosticsManager::recordBsecSample(
        s.bsecValid,
        iaqSensor.bsecStatus,
        iaqSensor.bme68xStatus,
        s.iaqAccuracy);
}

void SensorManager::updateSoundAndLight()
{
    SensorReadings &s = appState.sensors;

    s.auxStartMs = millis();
    s.sound = readSoundDb();

    const float rawLight = lightMeter.readLightLevel();
    const bool lightValid = std::isfinite(rawLight);
    if (lightValid)
    {
        s.light = rawLight + static_cast<float>(settings.lightOffset);
    }
    else
    {
        // Do not let an old finite reading make a failed BH1750 sample look
        // healthy. A failed read becomes explicitly invalid until the next
        // successful sample.
        s.light = NAN;
    }

    const bool soundValid = std::isfinite(s.sound);
    s.soundLightValid = soundValid && lightValid;
    DiagnosticsManager::recordLightSample(lightValid);
    s.auxSampleMs = millis();
    s.auxSampled = true;
}
