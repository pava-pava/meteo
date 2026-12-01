#include <config.h>

#if METEO_ENABLE_SENSEAIR_S8
#include "senseair_s8.h"

#include <Arduino.h>
#include <limits.h>
#include <SoftwareSerial.h>

namespace senseair_s8 {
namespace {
constexpr uint32_t warmupMs = 60 * 1000UL;
constexpr uint32_t responseTimeoutMs = 500;
// Senseair TDE2067: адрес 0xFE для одного датчика, чтение CO₂ из IR4.
constexpr uint8_t readCommand[] = {0xFE, 0x04, 0x00, 0x03, 0x00, 0x01, 0xD5, 0xC5};

constexpr uint16_t crcBits(uint16_t crc, uint8_t remaining) {
  return remaining == 0 ? crc
                        : crcBits((crc >> 1) ^ ((crc & 1) ? 0xA001 : 0), remaining - 1);
}

constexpr uint16_t modbusCrc(const uint8_t* bytes, size_t count, uint16_t crc = 0xFFFF) {
  return count == 0 ? crc : modbusCrc(bytes + 1, count - 1, crcBits(crc ^ bytes[0], 8));
}

constexpr uint16_t wordFromBytes(uint8_t high, uint8_t low) {
  return (static_cast<uint16_t>(high) << 8) | low;
}

constexpr int decodePpm(const uint8_t (&response)[7]) {
  return response[0] == readCommand[0] && response[1] == readCommand[1] && response[2] == 2 &&
                 modbusCrc(response, 5) == wordFromBytes(response[6], response[5]) &&
                 wordFromBytes(response[3], response[4]) <= INT_MAX
             ? static_cast<int>(wordFromBytes(response[3], response[4]))
             : -1;
}

constexpr uint8_t exampleResponse[] = {0xFE, 0x04, 0x02, 0x01, 0x90, 0xAC, 0xD8};
constexpr uint8_t corruptedResponse[] = {0xFE, 0x04, 0x02, 0x01, 0x91, 0xAC, 0xD8};
static_assert(modbusCrc(readCommand, 6) == 0xC5D5, "Incorrect Senseair S8 request CRC");
static_assert(decodePpm(exampleResponse) == 400, "Incorrect Senseair S8 CO2 decoding");
static_assert(decodePpm(corruptedResponse) == -1, "Senseair S8 frame with incorrect CRC accepted");

#if defined(ARDUINO_ARCH_AVR)
SoftwareSerial co2Serial(METEO_SENSEAIR_S8_RX_PIN, METEO_SENSEAIR_S8_TX_PIN);
#else
SoftwareSerial co2Serial;
#endif
uint32_t startedAt = 0;
bool warmedUp = false;
}  // namespace

void begin() {
#if defined(ARDUINO_ARCH_AVR)
  co2Serial.begin(9600);
#else
  co2Serial.begin(9600, SWSERIAL_8N1, METEO_SENSEAIR_S8_RX_PIN, METEO_SENSEAIR_S8_TX_PIN);
#endif
  startedAt = millis();
  warmedUp = false;
#if METEO_ENABLE_SERIAL_LOG
  Serial.println(F("Senseair S8 warming up (60 s)"));
#endif
}

Reading read() {
  if (!warmedUp) {
    if (millis() - startedAt < warmupMs) {
      return {0, false};
    }
    warmedUp = true;
  }

  while (co2Serial.available()) {
    co2Serial.read();
  }
  co2Serial.write(readCommand, sizeof(readCommand));

  uint8_t response[7];
  const uint32_t sentAt = millis();
  while (co2Serial.available() < static_cast<int>(sizeof(response))) {
    if (millis() - sentAt >= responseTimeoutMs) {
#if METEO_ENABLE_SERIAL_LOG
      Serial.println(F("Senseair S8 response timeout"));
#endif
      return {0, false};
    }
    yield();
  }

  for (auto& byte : response) {
    byte = static_cast<uint8_t>(co2Serial.read());
  }
  const int ppm = decodePpm(response);
  if (ppm < 0) {
#if METEO_ENABLE_SERIAL_LOG
    Serial.println(F("Senseair S8 invalid Modbus response"));
#endif
    return {0, false};
  }

#if METEO_ENABLE_SERIAL_LOG
  Serial.print(F("CO2 (ppm): "));
  Serial.println(ppm);
#endif
  return {ppm, true};
}

}  // namespace senseair_s8
#endif
