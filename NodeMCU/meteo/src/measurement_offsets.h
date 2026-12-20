#pragma once

#include <config.h>
#include <bme280/bme280.h>

#include <cmath>
#include <cstdint>

namespace measurement {

inline float addOffset(float value, float offset, float minimum, float maximum) {
  const float adjusted = value + offset;
  // Значения вне диапазона истории и телеметрии считаем недоступными.
  return adjusted >= minimum && adjusted <= maximum ? adjusted : NAN;
}

inline bme280::Reading adjustWeather(const bme280::Reading& raw) {
  return {
      addOffset(raw.temperature, METEO_BME280_TEMP_OFFSET_C, -100, 200),
      addOffset(raw.pressureMmHg, METEO_BME280_PRESSURE_OFFSET_MMHG, 0, 1500),
      addOffset(raw.humidity, METEO_BME280_HUMIDITY_OFFSET_PCT, 0, 100),
  };
}

inline float adjustDsTemperature(float raw) {
  return addOffset(raw, METEO_DS18B20_TEMP_OFFSET_C, -100, 200);
}

template <typename Reading>
Reading adjustCo2(Reading raw) {
  if (!raw.valid) {
    return raw;
  }
  const int64_t ppm = static_cast<int64_t>(raw.ppm) + METEO_CO2_OFFSET_PPM;
  // В истории CO2 хранится как ppm + 1. Ноль означает пропуск.
  return ppm >= 0 && ppm <= 65534 ? Reading{static_cast<int>(ppm), true} : Reading{0, false};
}

}  // namespace measurement
