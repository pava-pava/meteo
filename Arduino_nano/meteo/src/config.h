#pragma once

#include <Arduino.h>

// Пины классической Arduino Nano с ATmega328P.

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

// BME280 ------------------------------------------------------------------------------------------
#define METEO_BME280_SDA_PIN A4
#define METEO_BME280_SCL_PIN A5
#define METEO_BME280_I2C_ADDRESS 0x76

// DS18b20 -----------------------------------------------------------------------------------------
#define METEO_DS18B20_DATA_PIN 4

// CO2 Sensor --------------------------------------------------------------------------------------
// ABC: -1 — оставить настройку датчика, 0 — выключить, 1 — включить.
#ifndef METEO_MHZ19B_ABC
#define METEO_MHZ19B_ABC 1
#endif
#define METEO_MHZ19B_USE_PWM 0  // Nano: UART
#define METEO_MHZ19B_RX_PIN 2  // TX датчика
#define METEO_MHZ19B_TX_PIN 3  // RX датчика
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
#define METEO_TFT_SCK_PIN 13
#define METEO_TFT_MOSI_PIN 11
#define METEO_TFT_CS_PIN 10
#define METEO_TFT_DC_PIN 9
#define METEO_TFT_RST_PIN 8
#define METEO_TFT_ROTATION 0
#ifndef METEO_TFT_BGR
#define METEO_TFT_BGR 1  // Порядок каналов ILI9341: 1 — BGR, 0 — RGB.
#endif
// Цвет цифр CO2: 1 — по порогам (ppm), 0 — постоянный.
#ifndef METEO_TFT_CO2_COLOR
#define METEO_TFT_CO2_COLOR 0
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
#ifndef METEO_TFT_COLOR_TEST
#define METEO_TFT_COLOR_TEST 0  // 1 — показать красный, зелёный, синий и жёлтый при запуске.
#endif
#define METEO_TFT_BUFFERED 0  // У Nano 2 КБ SRAM


static_assert(METEO_ENABLE_SENSEAIR_S8 == 0 || METEO_ENABLE_SENSEAIR_S8 == 1,
              "METEO_ENABLE_SENSEAIR_S8 must be 0 or 1");
static_assert(!(METEO_ENABLE_SENSEAIR_S8 && METEO_ENABLE_MHZ19B),
              "Select only one CO2 sensor");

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

#if METEO_ENABLE_BME280 && defined(ARDUINO_ARCH_AVR)
static_assert(METEO_BME280_SDA_PIN == SDA && METEO_BME280_SCL_PIN == SCL,
              "Use the hardware I2C pins on AVR");
#endif

#if METEO_ENABLE_MHZ19B && !METEO_MHZ19B_USE_PWM
static_assert(METEO_MHZ19B_ABC == -1 || METEO_MHZ19B_ABC == 0 || METEO_MHZ19B_ABC == 1,
              "METEO_MHZ19B_ABC must be -1, 0 or 1");
#endif
