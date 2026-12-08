#pragma once
#include <cmath>
inline float mockLight = 145.0f;
class BH1750 { public: void begin() {} float readLightLevel() {return mockLight;} };
