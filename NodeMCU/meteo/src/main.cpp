#include <Arduino.h>
#include <math.h>

#include "config.h"
#include <bme280/bme280.h>
#include <display/display.h>
#include <ds18b20/ds18b20.h>
#if METEO_ENABLE_SENSEAIR_S8
#include <senseair_s8/senseair_s8.h>
namespace co2Sensor = senseair_s8;
#else
#include <mhz19b/mhz19b.h>
namespace co2Sensor = mhz19b;
#endif
#include "telemetry/telemetry.h"

void setup() {
#if METEO_ENABLE_SERIAL_LOG
  Serial.begin(9600);
  Serial.println("Start Serial Monitor");
#endif

#if METEO_ENABLE_DISPLAY
  // SPI назначает D6 как MISO. Вход MH-Z19B на D6 настраиваем после TFT.
  initDisplay();
#endif
#if METEO_ENABLE_MHZ19B || METEO_ENABLE_SENSEAIR_S8
  co2Sensor::begin();
#endif
#if METEO_ENABLE_BME280
  bme280::begin();
#endif
#if METEO_ENABLE_DS18B20
  ds18b20::begin();
#endif
#if METEO_ENABLE_WIFI
  telemetry::begin();
#endif
}

void loop() {
#if METEO_ENABLE_MHZ19B || METEO_ENABLE_SENSEAIR_S8
  [[maybe_unused]] const auto co2 = co2Sensor::read();
#elif METEO_ENABLE_DISPLAY || METEO_ENABLE_WIFI
  const co2Sensor::Reading co2{0, false};
#endif
#if METEO_ENABLE_BME280
  [[maybe_unused]] const auto weather = bme280::read();
#elif METEO_ENABLE_DISPLAY || METEO_ENABLE_WIFI
  const bme280::Reading weather{NAN, NAN, NAN};
#endif
#if METEO_ENABLE_DS18B20
  [[maybe_unused]] const float dsTemperature = ds18b20::readTemperature();
#elif METEO_ENABLE_DISPLAY || METEO_ENABLE_WIFI
  const float dsTemperature = NAN;
#endif
#if METEO_ENABLE_SERIAL_LOG
  Serial.println();
#endif

#if METEO_ENABLE_DISPLAY
  // Если DS18B20 недоступен, используем температуру BME280.
  const float temperature = isfinite(dsTemperature) ? dsTemperature : weather.temperature;
  updateDisplay(co2.ppm, co2.valid, temperature, weather.humidity, weather.pressureMmHg);
#endif
#if METEO_ENABLE_WIFI
  telemetry::publish({weather.temperature, dsTemperature, weather.humidity,
                      weather.pressureMmHg, co2.ppm, co2.valid});
#endif
  delay(3000);
}
