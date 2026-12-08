#pragma once
#include <Arduino.h>
#include <Wire.h>
using bsec_virtual_sensor_t = int;
constexpr int BSEC_OK=0, BME68X_OK=0, BME68X_I2C_ADDR_HIGH=0x77;
constexpr float BSEC_SAMPLE_RATE_LP=1.0f;
constexpr int BSEC_OUTPUT_IAQ=1, BSEC_OUTPUT_STATIC_IAQ=2, BSEC_OUTPUT_CO2_EQUIVALENT=3;
constexpr int BSEC_OUTPUT_BREATH_VOC_EQUIVALENT=4, BSEC_OUTPUT_RAW_TEMPERATURE=5;
constexpr int BSEC_OUTPUT_RAW_PRESSURE=6, BSEC_OUTPUT_RAW_HUMIDITY=7, BSEC_OUTPUT_RAW_GAS=8;
constexpr int BSEC_OUTPUT_STABILIZATION_STATUS=9, BSEC_OUTPUT_RUN_IN_STATUS=10;
constexpr int BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE=11;
constexpr int BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY=12, BSEC_OUTPUT_GAS_PERCENTAGE=13;
struct BsecMockInput {
    float iaq=101.5f, temperature=23.0f, humidity=44.0f, pressure=101300.0f;
    float co2Equivalent=760.0f, breathVocEquivalent=1.5f;
    float gasResistance=100000.0f, gasPercentage=42.25f;
    float stabStatus=1.0f, runInStatus=0.0f;
    uint8_t iaqAccuracy=2;
    int bsecStatus=0, bme68xStatus=0;
    bool newData=true;
};
inline BsecMockInput bsecMock;
class Bsec {
public:
    float iaq=0,temperature=0,humidity=0,pressure=0,co2Equivalent=0,breathVocEquivalent=0;
    float gasResistance=0,gasPercentage=0,stabStatus=0,runInStatus=0;
    uint8_t iaqAccuracy=0;
    int bsecStatus=0,bme68xStatus=0;
    void begin(int, TwoWire &) {}
    void updateSubscription(bsec_virtual_sensor_t [], uint8_t,float) {}
    bool run(){
        iaq=bsecMock.iaq;temperature=bsecMock.temperature;humidity=bsecMock.humidity;
        pressure=bsecMock.pressure;co2Equivalent=bsecMock.co2Equivalent;
        breathVocEquivalent=bsecMock.breathVocEquivalent;
        gasResistance=bsecMock.gasResistance;gasPercentage=bsecMock.gasPercentage;
        stabStatus=bsecMock.stabStatus;runInStatus=bsecMock.runInStatus;
        iaqAccuracy=bsecMock.iaqAccuracy;bsecStatus=bsecMock.bsecStatus;
        bme68xStatus=bsecMock.bme68xStatus;return bsecMock.newData;
    }
};
