# BSEC telemetry and sound diagnostics

Eight additional BSEC measurements use the existing `SensorData` envelope with `sensorType: Message` and individually registered backend IDs. The query selectors below are not MQTT sensor types.

| Selector | Meaning | Unit | Transmission |
|---|---|---|---|
| IAQ | BSEC IAQ index | index | deadband + periodic |
| BreathVOC | BSEC breath VOC equivalent | ppm equivalent | deadband + periodic |
| EstimatedCO2 | BSEC CO2 equivalent, not NDIR CO2 | ppm equivalent | deadband + periodic |
| GasResistance | raw gas resistance | ohm | periodic |
| GasPercentage | BSEC virtual output | % | periodic |
| IAQAccuracy | BSEC accuracy state | integer | change + periodic |
| StabilizationStatus | BSEC stabilization state | integer | change + periodic |
| RunInStatus | BSEC run-in state | integer | change + periodic |

Legacy `Gas`, `AirQuality`, `CO2` retain their original semantics (IAQ, BreathVOC, EstimatedCO2, respectively). Legacy IDs remain NVS-configurable. New IDs are compile-time: copy `include/BsecSensorIds.example.h` to `include/BsecSensorIds.local.h`, set your own IDs, and rebuild. Never commit the local header. The tracked defaults are placeholders and will not resolve to real backend records. The backend must register each new record as `Message` if using this protocol.

Sound diagnostics expose ADC min/mean/max voltage and validity. The retained inverted transfer function is provisional, specific to the tested hardware response, and is NOT the manufacturer's nominal SEN0232 response. The default `ROOM_MONITOR_SOUND_INVERTED=1` preserves the working variant. For nominal wiring use `-DROOM_MONITOR_SOUND_INVERTED=0` in PlatformIO build flags. Validate the actual voltage response and calibrate against a reference sound level meter; do not treat uncalibrated data as accurate dBA. Invalid voltages or out-of-range calculated readings are omitted; healthy light and BSEC reporting continue.

## MQTT thresholds

Send plain text on your configured command topic, retain OFF. `Cfrr1` reads settings; `Ping1` tests connectivity. Deadbands are stored in NVS. Avoid zero thresholds.

| Measurement | Example command | Default deadband |
|---|---|---|
| Temperature | Dfte0.5 | 0.5 °C |
| Humidity | Dfhu2 | 2 % RH |
| Pressure | Dfap1 | 1 hPa |
| IAQ / Gas | Dfaq5 | 5 |
| EstimatedCO2 / CO2 | Dfco25 | 25 ppm equivalent |
| BreathVOC / AirQuality | Dfvo0.1 | 0.1 ppm equivalent |
| Sound | Dfso3 | 3 dBA |
| Light | Dfli20 | 20 lux |

See [MQTT_QUERY_HELP.md](MQTT_QUERY_HELP.md) for on-demand measurements.
