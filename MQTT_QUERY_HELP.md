# Room Monitor v7.3.2 — MQTT sensor queries (public source)

This source release adds queries to periodic and deadband reporting. Legacy sensor mappings are unchanged. Configure your own BSEC IDs privately; see the README and BSEC_TELEMETRY.md. No partition or dependency changes.

## Sending a query

Use the device's configured MQTT subscription topic (see Configuration). Send plain text, not JSON, with retain OFF. Read the configured publish topic for responses. Use only the credentials and TLS configuration already authorized for the device.

- `GetS:<selector>`: latest available valid reading, subject to existing health-age limits (BSEC 30 s; auxiliary 60 s).
- `GetF:<selector>`: wait for a valid BSEC acquisition and/or auxiliary acquisition started strictly after command receipt. Normal schedules are preserved: BSEC LP approximately 3 s; sound/light normally 20 s. No extra ADC/I2C acquisitions are forced. A mixed group uses the latest qualifying readings at response time, not a simultaneous hardware snapshot.
- Examples: `GetS:Temperature`, `GetS:IAQ,Sound`, `GetF:All`, `GetF:Comfort`, `GetS:IAQ, GasResistance`.

| Selector | Measurements |
| --- | --- |
| Temperature | Temperature |
| Humidity | Humidity |
| Pressure | Pressure |
| Light | Light |
| Sound | Sound |
| IAQ | BSEC IAQ |
| BreathVOC | Breath VOC equivalent |
| EstimatedCO2 | CO2 equivalent |
| GasResistance | Raw gas resistance |
| GasPercentage | BSEC gas percentage |
| IAQAccuracy | IAQ accuracy |
| StabilizationStatus | Stabilization state |
| RunInStatus | Run-in state |
| Gas | Legacy IAQ |
| AirQualityLegacy | Legacy Breath VOC equivalent |
| CO2 | Legacy CO2 equivalent |
| Comfort | Temperature, Humidity, Light, Sound |
| AirQuality | IAQ, BreathVOC, EstimatedCO2 (group, not legacy alias) |
| Diagnostics | IAQAccuracy, StabilizationStatus, RunInStatus |
| BSEC | Temperature, Humidity, Pressure, eight explicit BSEC records and three legacy aliases |
| All | All 16 measurement records, excluding IP/MAC/alive metadata |

Selectors are case-sensitive; comma-separated selections may mix groups and individual names. Duplicate selections are removed. Invalid selectors reject the whole request. One outstanding query at a time; minimum one second between accepted queries. Fresh query deadline is 25 seconds; available qualifying readings are returned at the deadline, otherwise no response. Invalid individual readings are omitted, and a query with no valid records emits no MQTT payload. Rejected/busy requests and incomplete responses are logged to serial; no new error or acknowledgement envelope is introduced. Allow at least 30 seconds before retrying a fresh request, and do not send retained query commands.

## Response format

Same SensorData envelope and configured node ID. Legacy sensor types/IDs remain unchanged; eight BSEC records use Message and privately configured IDs. A mixed query can produce two messages (legacy and explicit BSEC), matching the existing separation. Example (illustrative value):

```json
{"dataType":"SensorData","data":[{"nodeId":"EXAMPLE-NODE","sensorType":"Message","sensorId":"CONFIGURE_BSEC_IAQ_ID","value":"65.42"}]}
```

No request ID, timestamp, completion marker, or distinct query topic is added because backend support is unverified. The backend cannot unambiguously correlate a reply with a query in the presence of ordinary telemetry, or infer whether missing readings were invalid, lost, or omitted. If strict request/reply or AoI measurement is required, a separately agreed metadata/response protocol is needed. Queries bypass thresholds and do not reset periodic timers or update last-sent references. Queueing and delivery retain the existing MQTT behavior; not a guaranteed response SLA.

## Build and test

From the project root:

```
python tools/validate_project.py
python tools/check_inline_js.py
python test/test_bsec_telemetry_host.py
pio run -e esp32doit-devkit-v1
```

The host test requires g++ (WSL/Linux is fine). Build and confirm flash size before OTA: the private query build used 99.3% of the application partition. No partition changes are authorized. When upgrading from the original public v7.3.2 release, build both firmware and SPIFFS because dashboard assets changed. Test one node first, with its own registered IDs. Preserve NVS and do not erase flash.

Device checks: verify Ping1/Cfrr1 and deadband/periodic telemetry before and after queries; send GetS:IAQ, GetS:All, GetF:Comfort and GetF:IAQ,Sound; verify only selected IDs in query responses and unchanged periodic schedule. Compare against local readings. Simulate invalid sensor values on a bench device and check that no invalid value is transmitted. Verify query timeout and busy/rate-limit handling. Do not deploy widely until build and live tests pass.

Generate Secrets.h locally; never publish it. The sound conversion remains provisional and requires reference calibration.
