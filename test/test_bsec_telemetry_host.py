#!/usr/bin/env python3
"""Host-only regression for the actual SensorManager/TelemetryService C++ source.

This is intentionally *not* a substitute for the PlatformIO ESP32 build.
Run from the repository root with `python test/test_bsec_telemetry_host.py`.
"""
from __future__ import annotations

import json
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="room-monitor-bsec-") as temp:
        exe = Path(temp) / "bsec_host"
        subprocess.run(
            [
                "g++", "-std=c++17", "-DROOM_MONITOR_PUBLIC_TEST=1", "-Wall", "-Wextra", "-Werror",
                "-I" + str(ROOT / "test/bsec_stubs"),
                "-I" + str(ROOT / "include"),
                str(ROOT / "src/SensorManager.cpp"),
                str(ROOT / "src/TelemetryService.cpp"),
                str(ROOT / "src/QueryManager.cpp"),
                str(ROOT / "test/bsec_telemetry_host.cpp"),
                "-o", str(exe),
            ],
            cwd=ROOT, check=True,
        )
        result = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, check=True)

    groups: dict[str, list[dict]] = {}
    for line in result.stdout.splitlines():
        label, document = line.split("\t", 1)
        groups.setdefault(label, []).append(json.loads(document))
    tests = 0

    def check(ok: bool, message: str) -> None:
        nonlocal tests
        tests += 1
        assert ok, message

    def records(label: str) -> list[dict]:
        result = []
        for msg in groups.get(label, []):
            check(msg.get("dataType") == "SensorData", f"bad envelope in {label}")
            check(isinstance(msg.get("data"), list), f"bad data in {label}")
            for item in msg["data"]:
                check(set(item) == {"nodeId", "sensorType", "sensorId", "value"}, f"bad record in {label}")
                check(item["nodeId"] == "TestRoom", f"bad nodeId in {label}")
                check(isinstance(item["value"], str), f"bad value type in {label}")
                result.append(item)
        return result

    registered = {'IAQ': 'CONFIGURE_BSEC_IAQ_ID', 'BreathVOC': 'CONFIGURE_BSEC_BreathVOC_ID', 'EstimatedCO2': 'CONFIGURE_BSEC_EstimatedCO2_ID', 'GasResistance': 'CONFIGURE_BSEC_GasResistance_ID', 'GasPercentage': 'CONFIGURE_BSEC_GasPercentage_ID', 'IAQAccuracy': 'CONFIGURE_BSEC_IAQAccuracy_ID', 'StabilizationStatus': 'CONFIGURE_BSEC_StabilizationStatus_ID', 'RunInStatus': 'CONFIGURE_BSEC_RunInStatus_ID'}
    by_id = {sid: name for name, sid in registered.items()}

    def measurement(item: dict) -> str:
        return by_id.get(item["sensorId"], item["sensorType"])

    full = records("full")
    lookup = {measurement(item): item for item in full}
    expected = {
        "Temperature", "Humidity", "Pressure", "Sound", "Light",
        "AirQuality", "Gas", "CO2",  # Legacy: must not disappear.
        "IAQ", "BreathVOC", "EstimatedCO2", "GasResistance",
        "GasPercentage", "IAQAccuracy", "StabilizationStatus", "RunInStatus",
    }
    check(expected <= lookup.keys(), "periodic full transmission missing sensor types")
    check(len(groups.get("full", [])) == 2, "full send must isolate new fields in a second MQTT envelope")
    legacy_full = {x["sensorType"] for x in groups["full"][0]["data"]}
    explicit_full = {measurement(x) for x in groups["full"][1]["data"]}
    check(len(legacy_full) == 9 and len(groups["full"][0]["data"]) == 12,
          "legacy full message changed its original 12-record structure")
    check({"AirQuality", "Gas", "CO2"} <= legacy_full, "legacy aliases missing from original envelope")
    check(legacy_full.isdisjoint(explicit_full), "new sensor types leaked into the legacy full envelope")
    for legacy, modern in [("AirQuality", "BreathVOC"), ("Gas", "IAQ"), ("CO2", "EstimatedCO2")]:
        check(lookup[legacy]["value"] == lookup[modern]["value"], f"legacy {legacy} does not match {modern}")
    check(lookup["AirQuality"]["value"] == "1.70", "VOC calibration/offset changed")
    check(lookup["Gas"]["value"] == "104.00", "IAQ calibration/offset changed")
    check(lookup["CO2"]["value"] == "770.00", "eCO2 calibration/offset changed")
    check(lookup["Temperature"]["value"] == "24.00", "temperature calibration changed")
    check(lookup["Pressure"]["value"] == "1013.00", "pressure conversion changed")
    check(lookup["Light"]["value"] == "145", "light acquisition changed")
    check(lookup["Sound"]["value"] == "110", "sound acquisition changed")
    check(lookup["GasResistance"]["value"] == "100000.00", "raw resistance mismatch")
    check(lookup["GasPercentage"]["value"] == "42.25", "gas percentage mismatch")
    check(lookup["IAQAccuracy"]["value"] == "2", "iaq accuracy must be integer string")
    check(lookup["StabilizationStatus"]["value"] == "1", "stabilization must be integer string")
    check(lookup["RunInStatus"]["value"] == "0", "run-in must be integer string")
    for name, sid in [("CO2", "legacy-co2"), ("AirQuality", "legacy-aq"), ("Gas", "legacy-gas")]:
        check(lookup[name]["sensorId"] == sid, f"legacy {name} ID changed")
    for name in ["IAQ", "BreathVOC", "EstimatedCO2", "GasResistance", "GasPercentage", "IAQAccuracy", "StabilizationStatus", "RunInStatus"]:
        check(lookup[name]["sensorId"] == registered[name], f"explicit {name} ID mismatch")
        check(lookup[name]["sensorType"] == "Message", f"explicit {name} wire type mismatch")
    check(not groups.get("unchanged"), "full send failed to sync deadband references")
    check(not groups.get("status-unchanged"), "status was republished when unchanged")
    check(not groups.get("invalid-core"), "invalid BSEC sample was published")
    check(not groups.get("bsec-error"), "BSEC error sample was published")
    events = records("status")
    check({measurement(x) for x in events} == {"IAQAccuracy", "StabilizationStatus", "RunInStatus"}, "status-only event had unexpected records")
    check({measurement(x): x["value"] for x in events} == {"IAQAccuracy": "3", "StabilizationStatus": "0", "RunInStatus": "1"}, "status value mismatch")
    changed = groups["changed-iaq"]
    check(len(changed) == 2, "IAQ event should queue one original legacy message and one explicit message")
    check(len(changed[0]["data"]) == 1 and changed[0]["data"][0]["sensorType"] == "Gas",
          "IAQ event legacy envelope was changed")
    pair = records("changed-iaq")
    check({measurement(x) for x in pair} == {"Gas", "IAQ"}, "IAQ event did not pair legacy/explicit")
    check(pair[0]["value"] == pair[1]["value"] == "114.00", "paired IAQ value mismatch")
    invalid = {measurement(x) for x in records("invalid-optional")}
    check("GasResistance" not in invalid and "GasPercentage" not in invalid, "invalid optional floats published")
    check("StabilizationStatus" not in invalid and "RunInStatus" not in invalid, "invalid float status published")
    check({"IAQ", "BreathVOC", "EstimatedCO2", "IAQAccuracy"} <= invalid, "valid core fields vanished when an optional output failed")
    for label, entries in groups.items():
        for entry in entries:
            for item in entry.get("data", []):
                if item["sensorId"] in by_id:
                    check(item["sensorType"] == "Message", f"registered ID has wrong wire type: {label}")
                check(item["value"].lower() not in ("nan", "inf", "-inf", "infinity"), f"nonfinite value serialized: {label}")
    bad = {measurement(x) for x in records("bad-sound-full")}
    check("Sound" not in bad and {"Light", "IAQ", "Gas", "Temperature"} <= bad, "invalid sound blocked healthy periodic telemetry")
    evt = records("bad-sound-event")
    check(any(x["sensorType"] == "Light" for x in evt) and not any(x["sensorType"] == "Sound" for x in evt), "invalid sound blocked light or was sent")
    recovery = records("sound-recovery")
    check(any(x["sensorType"] == "Sound" and x["value"] == "130" for x in recovery), "valid sound recovery not sent")
    def query_names(label):
        return {measurement(x) for x in records(label)}
    check(query_names("query-mixed") == {"IAQ", "Sound"}, "mixed query wrong selection")
    check(len(groups["query-mixed"]) == 2, "query must isolate explicit records")
    check(query_names("query-all") == expected, "all query missing measurement or includes device metadata")
    check(query_names("query-fresh-temp") == {"Temperature"}, "fresh query wrong selection")
    check(records("query-fresh-temp")[0]["value"] == "28.00", "fresh query returned old sample")
    check("Temperature" in query_names("query-event-preserved"), "query changed deadband reference")
    check(query_names("query-fresh-group") == {"IAQ", "Light"}, "fresh group wrong selection")
    check({measurement(x):x["value"] for x in records("query-fresh-group")} == {"IAQ":"132.50", "Light":"333"}, "fresh group wrong values")
    check(query_names("query-timeout-partial") == {"IAQ"}, "timeout must omit non-fresh auxiliary values")
    check(query_names("query-invalid-sound") == {"Light"}, "invalid sound leaked or blocked light")
    for label in ["query-no-deadband", "query-rate-limited", "query-fresh-wait", "query-group-wait", "query-group-bsec-only", "query-timeout-wait", "query-stale", "query-invalid-bsec"]:
        check(not groups.get(label), f"unexpected query response: {label}")
    check(groups.get("done") == [{}], "host scenario did not finish")
    print(f"BSEC host regression passed: {tests} assertions; {sum(len(x) for x in groups.values()) - 1} MQTT payloads parsed.")


if __name__ == "__main__":
    main()
