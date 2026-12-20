#pragma once

#include <Arduino.h>

// 1 — включить модуль, 0 — выключить.
// Пины указаны по маркировке платы NodeMCU.

#ifndef METEO_ENABLE_SERIAL_LOG
#define METEO_ENABLE_SERIAL_LOG 0  // Диагностика через USB-UART, 9600 бод
#endif

#ifndef METEO_ENABLE_BME280
#define METEO_ENABLE_BME280 1   // I²C
#endif

#ifndef METEO_ENABLE_DS18B20
#define METEO_ENABLE_DS18B20 1  // 1-Wire
#endif

#ifndef METEO_ENABLE_SENSEAIR_S8
#define METEO_ENABLE_SENSEAIR_S8 1  // 1 — использовать Senseair S8 по UART
#endif
#ifndef METEO_ENABLE_MHZ19B
#define METEO_ENABLE_MHZ19B (!METEO_ENABLE_SENSEAIR_S8)
#endif

#ifndef METEO_ENABLE_DISPLAY
#define METEO_ENABLE_DISPLAY 1  // ILI9341
#endif

#ifndef METEO_ENABLE_WIFI
#define METEO_ENABLE_WIFI 1  // Wi-Fi, параметры в telemetry/meteo_secrets.h
#endif


// Поправки к показаниям. Результат = измеренное значение + поправка.
#ifndef METEO_BME280_TEMP_OFFSET_C
#define METEO_BME280_TEMP_OFFSET_C 0.0f
#endif
#ifndef METEO_DS18B20_TEMP_OFFSET_C
#define METEO_DS18B20_TEMP_OFFSET_C 0.0f
#endif
#ifndef METEO_BME280_HUMIDITY_OFFSET_PCT
#define METEO_BME280_HUMIDITY_OFFSET_PCT 0.0f  // Процентные пункты
#endif
#ifndef METEO_BME280_PRESSURE_OFFSET_MMHG
#define METEO_BME280_PRESSURE_OFFSET_MMHG 0.0f  // мм рт. ст.
#endif
#ifndef METEO_CO2_OFFSET_PPM
#define METEO_CO2_OFFSET_PPM 0  // Целое число ppm для выбранного датчика CO2
#endif

// BME280 ------------------------------------------------------------------------------------------
#define METEO_BME280_SDA_PIN D3
#define METEO_BME280_SCL_PIN D4
#define METEO_BME280_I2C_ADDRESS 0x76

// DS18b20 -----------------------------------------------------------------------------------------
#define METEO_DS18B20_DATA_PIN D2

// CO2 Sensor --------------------------------------------------------------------------------------
// 1 — читать PWM, 0 — использовать UART и настройку ABC ниже.
#ifndef METEO_MHZ19B_USE_PWM
#define METEO_MHZ19B_USE_PWM 0
#endif
#define METEO_MHZ19B_PWM_PIN D6  // GPIO12. SDO/MISO дисплея к D6 не подключать.
#define METEO_MHZ19B_PWM_RANGE_PPM 5000  // Верхний предел PWM вашего экземпляра.

// ABC: -1 — оставить настройку датчика, 0 — выключить, 1 — включить.
#ifndef METEO_MHZ19B_ABC
#define METEO_MHZ19B_ABC 1
#endif
#define METEO_MHZ19B_RX_PIN D6  // TX датчика
#define METEO_MHZ19B_TX_PIN D0  // RX датчика
// По умолчанию Senseair S8 подключается к тем же пинам UART.
#ifndef METEO_SENSEAIR_S8_RX_PIN
#define METEO_SENSEAIR_S8_RX_PIN METEO_MHZ19B_RX_PIN  // TX датчика
#endif
#ifndef METEO_SENSEAIR_S8_TX_PIN
#define METEO_SENSEAIR_S8_TX_PIN METEO_MHZ19B_TX_PIN  // RX датчика
#endif

// DISPLAY -----------------------------------------------------------------------------------------
// Пины аппаратного SPI фиксированы. Для других SCK/MOSI выберите программный SPI.
#define METEO_TFT_HARDWARE_SPI 1
#define METEO_TFT_SCK_PIN D5
#define METEO_TFT_MOSI_PIN D7
#define METEO_TFT_CS_PIN D8
#define METEO_TFT_DC_PIN D1
#define METEO_TFT_RST_PIN -1  // RST дисплея не управляется GPIO
#define METEO_TFT_ROTATION 0

// Цвет цифр CO2: 1 — по порогам (ppm), 0 — постоянный.
#ifndef METEO_TFT_CO2_COLOR
#define METEO_TFT_CO2_COLOR 1
#endif
#ifndef METEO_TFT_CO2_AMBER_PPM
#define METEO_TFT_CO2_AMBER_PPM 800
#endif
#ifndef METEO_TFT_CO2_RED_PPM
#define METEO_TFT_CO2_RED_PPM 1500
#endif
#ifndef METEO_TFT_CO2_HYSTERESIS_PPM
#define METEO_TFT_CO2_HYSTERESIS_PPM 50  // На сколько ppm ниже порога вернуть прежний цвет.
#endif
#ifndef METEO_TFT_BGR
#define METEO_TFT_BGR 0  // Порядок каналов ILI9341: 1 — BGR, 0 — RGB.
#endif
#ifndef METEO_TFT_COLOR_TEST
#define METEO_TFT_COLOR_TEST 0  // 1 — показать красный, зелёный, синий и жёлтый при запуске.
#endif
#define METEO_TFT_BUFFERED 1
#ifndef METEO_TFT_HISTORY
#define METEO_TFT_HISTORY 1  // 1 — сравнение показаний с историей на TFT.
#endif
#ifndef METEO_TFT_HISTORY_PERSIST
#define METEO_TFT_HISTORY_PERSIST 1  // 1 — сохранять историю TFT во флеш раз в час.
#endif

// Telemetry -----------------------------------------------------------------------------------------
#ifndef METEO_STATION_ID
#define METEO_STATION_ID "meteo-1"
#endif

static_assert(METEO_ENABLE_SENSEAIR_S8 == 0 || METEO_ENABLE_SENSEAIR_S8 == 1,
              "METEO_ENABLE_SENSEAIR_S8 must be 0 or 1");
static_assert(!(METEO_ENABLE_SENSEAIR_S8 && METEO_ENABLE_MHZ19B),
              "Select only one CO2 sensor");

static_assert(METEO_ENABLE_SERIAL_LOG == 0 || METEO_ENABLE_SERIAL_LOG == 1,
              "METEO_ENABLE_SERIAL_LOG must be 0 or 1");
static_assert(METEO_ENABLE_WIFI == 0 || METEO_ENABLE_WIFI == 1,
              "METEO_ENABLE_WIFI must be 0 or 1");
static_assert(METEO_ENABLE_DISPLAY == 0 || METEO_ENABLE_DISPLAY == 1,
              "METEO_ENABLE_DISPLAY must be 0 or 1");
static_assert(METEO_ENABLE_BME280 == 0 || METEO_ENABLE_BME280 == 1,
              "METEO_ENABLE_BME280 must be 0 or 1");
static_assert(METEO_ENABLE_MHZ19B == 0 || METEO_ENABLE_MHZ19B == 1,
              "METEO_ENABLE_MHZ19B must be 0 or 1");
static_assert(METEO_ENABLE_DS18B20 == 0 || METEO_ENABLE_DS18B20 == 1,
              "METEO_ENABLE_DS18B20 must be 0 or 1");

static_assert(METEO_CO2_OFFSET_PPM >= -65534 && METEO_CO2_OFFSET_PPM <= 65534 &&
                  static_cast<int>(METEO_CO2_OFFSET_PPM) == METEO_CO2_OFFSET_PPM,
              "METEO_CO2_OFFSET_PPM must be an integer between -65534 and 65534");
static_assert(METEO_TFT_HISTORY == 0 || METEO_TFT_HISTORY == 1,
              "METEO_TFT_HISTORY must be 0 or 1");
static_assert(METEO_TFT_HISTORY_PERSIST == 0 || METEO_TFT_HISTORY_PERSIST == 1,
              "METEO_TFT_HISTORY_PERSIST must be 0 or 1");
static_assert(METEO_TFT_BGR == 0 || METEO_TFT_BGR == 1, "METEO_TFT_BGR must be 0 or 1");
static_assert(METEO_TFT_COLOR_TEST == 0 || METEO_TFT_COLOR_TEST == 1,
              "METEO_TFT_COLOR_TEST must be 0 or 1");
static_assert(METEO_TFT_CO2_COLOR == 0 || METEO_TFT_CO2_COLOR == 1,
              "METEO_TFT_CO2_COLOR must be 0 or 1");
#if METEO_ENABLE_DISPLAY && METEO_TFT_CO2_COLOR
static_assert(0 < METEO_TFT_CO2_AMBER_PPM &&
                  METEO_TFT_CO2_AMBER_PPM < METEO_TFT_CO2_RED_PPM &&
                  METEO_TFT_CO2_RED_PPM <= 32767,
              "CO2 thresholds must satisfy 0 < amber < red <= 32767");
static_assert(0 <= METEO_TFT_CO2_HYSTERESIS_PPM &&
                  METEO_TFT_CO2_HYSTERESIS_PPM < METEO_TFT_CO2_AMBER_PPM,
              "CO2 hysteresis must be nonnegative and below the amber threshold");
#endif

#if METEO_ENABLE_DISPLAY && METEO_TFT_HARDWARE_SPI
static_assert(METEO_TFT_SCK_PIN == SCK && METEO_TFT_MOSI_PIN == MOSI,
              "Use the board SPI pins or set METEO_TFT_HARDWARE_SPI to 0");
#endif

#if METEO_ENABLE_MHZ19B && METEO_MHZ19B_USE_PWM
static_assert(METEO_MHZ19B_PWM_PIN != 16, "ESP8266 GPIO16 does not support interrupts");
static_assert(!METEO_ENABLE_DS18B20 || METEO_MHZ19B_PWM_PIN != METEO_DS18B20_DATA_PIN,
              "MH-Z19B PWM and DS18B20 must use separate pins");
static_assert(METEO_MHZ19B_PWM_RANGE_PPM == 2000 || METEO_MHZ19B_PWM_RANGE_PPM == 5000 ||
                  METEO_MHZ19B_PWM_RANGE_PPM == 10000,
              "Select the PWM range of your MH-Z19B module");
#endif

#if METEO_ENABLE_MHZ19B && !METEO_MHZ19B_USE_PWM
static_assert(METEO_MHZ19B_ABC == -1 || METEO_MHZ19B_ABC == 0 || METEO_MHZ19B_ABC == 1,
              "METEO_MHZ19B_ABC must be -1, 0 or 1");
#endif

#if METEO_ENABLE_WIFI
#if !__has_include("telemetry/meteo_secrets.h")
#error "Copy src/telemetry/meteo_secrets.h.example to meteo_secrets.h and fill in the settings"
#endif
#include "telemetry/meteo_secrets.h"

namespace meteo_config {
constexpr bool validStationId(const char* station, size_t size) {
  if (size < 2 || size > 33) {
    return false;
  }
  for (size_t i = 0; i + 1 < size; ++i) {
    const char c = station[i];
    if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
        !(c >= '0' && c <= '9') && c != '_' && c != '-') {
      return false;
    }
  }
  return true;
}
}  // namespace meteo_config

static_assert(meteo_config::validStationId(METEO_STATION_ID, sizeof(METEO_STATION_ID)), "METEO_STATION_ID must be 1-32 ASCII letters, digits, underscores or hyphens");
static_assert(sizeof(METEO_TOKEN) >= 17, "METEO_TOKEN must be at least 16 characters");
#endif
