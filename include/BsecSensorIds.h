#pragma once

// Non-production defaults. Copy BsecSensorIds.example.h to BsecSensorIds.local.h
// and replace placeholders privately for each deployment.
#if !defined(ROOM_MONITOR_PUBLIC_TEST) && __has_include("BsecSensorIds.local.h")
#include "BsecSensorIds.local.h"
#else
namespace BsecSensorIds
{
constexpr char IAQ[] = "CONFIGURE_BSEC_IAQ_ID";
constexpr char BreathVOC[] = "CONFIGURE_BSEC_BreathVOC_ID";
constexpr char EstimatedCO2[] = "CONFIGURE_BSEC_EstimatedCO2_ID";
constexpr char GasResistance[] = "CONFIGURE_BSEC_GasResistance_ID";
constexpr char GasPercentage[] = "CONFIGURE_BSEC_GasPercentage_ID";
constexpr char IAQAccuracy[] = "CONFIGURE_BSEC_IAQAccuracy_ID";
constexpr char StabilizationStatus[] = "CONFIGURE_BSEC_StabilizationStatus_ID";
constexpr char RunInStatus[] = "CONFIGURE_BSEC_RunInStatus_ID";
}
#endif
