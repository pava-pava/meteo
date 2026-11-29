#include "../config.h"

#if METEO_ENABLE_WIFI
#include "telemetry.h"

#include <Arduino.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <cmath>
#include <cstdio>

#if !__has_include("meteo_secrets.h")
#error "Copy src/telemetry/meteo_secrets.h.example to meteo_secrets.h and fill in the settings"
#endif
#include "meteo_secrets.h"

namespace telemetry {
namespace {
constexpr uint32_t sampleIntervalMs = 30 * 1000;
constexpr uint32_t retryIntervalMs = 5 * 1000;
constexpr uint16_t requestTimeoutMs = 700;
constexpr char station[] = METEO_STATION_ID;

constexpr bool validStationId() {
  if (sizeof(station) < 2 || sizeof(station) > 33) {
    return false;
  }
  for (size_t i = 0; i + 1 < sizeof(station); ++i) {
    const char c = station[i];
    if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
        !(c >= '0' && c <= '9') && c != '_' && c != '-') {
      return false;
    }
  }
  return true;
}

static_assert(validStationId(), "METEO_STATION_ID must be 1-32 ASCII letters, digits, underscores or hyphens");
static_assert(sizeof(METEO_TOKEN) >= 17, "METEO_TOKEN must be at least 16 characters");

char bootId[17];
char payload[320];
uint32_t sequence = 0;
uint32_t windowStartedAt = 0;
bool windowStarted = false;
uint32_t lastAttemptAt = 0;
bool pending = false;

struct Average {
  float sum = 0;
  uint32_t count = 0;

  void add(float value) {
    if (std::isfinite(value)) {
      sum += value;
      ++count;
    }
  }

  float value() const {
    return count == 0 ? NAN : sum / count;
  }
};

struct {
  Average temperatureBme;
  Average temperatureDs;
  Average humidity;
  Average pressure;
  Average co2;
} window;

void formatMetric(char (&output)[20], float value, int decimals) {
  if (std::isfinite(value)) {
    std::snprintf(output, sizeof(output), "%.*f", decimals, value);
  } else {
    std::snprintf(output, sizeof(output), "null");
  }
}

bool prepareSample() {
  char bme[20], ds[20], humidity[20], pressure[20], co2[12];
  formatMetric(bme, window.temperatureBme.value(), 2);
  formatMetric(ds, window.temperatureDs.value(), 2);
  formatMetric(humidity, window.humidity.value(), 2);
  formatMetric(pressure, window.pressure.value(), 1);
  if (window.co2.count != 0) {
    std::snprintf(co2, sizeof(co2), "%ld", std::lround(window.co2.value()));
  } else {
    std::snprintf(co2, sizeof(co2), "null");
  }
  const int size = std::snprintf(
      payload, sizeof(payload),
      "{\"station\":\"%s\",\"boot\":\"%s\",\"seq\":%lu,"
      "\"temp_bme_c\":%s,\"temp_ds_c\":%s,\"humidity_pct\":%s,"
      "\"pressure_mmhg\":%s,\"co2_ppm\":%s}",
      station, bootId, static_cast<unsigned long>(sequence), bme, ds, humidity, pressure, co2);
  return size > 0 && size < static_cast<int>(sizeof(payload));
}

int sendSample() {
  WiFiClient connection;
  HTTPClient request;
  if (!request.begin(connection, METEO_ROUTER_URL)) {
    return -1;
  }
  request.setTimeout(requestTimeoutMs);
  request.setReuse(false);
  request.addHeader(F("Authorization"), F("Bearer " METEO_TOKEN));
  request.addHeader(F("Content-Type"), F("application/json"));
  const int status = request.POST(payload);
  request.end();
  return status;
}
}  // namespace

void begin() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(METEO_WIFI_SSID, METEO_WIFI_PASSWORD);

  // Идентификатор загрузки вместе с номером отсчёта позволяет распознать повторную отправку.
  const unsigned long high = ESP.random();
  const unsigned long low = ESP.random();
  std::snprintf(bootId, sizeof(bootId), "%08lx%08lx", high, (high == 0 && low == 0) ? 1UL : low);
  lastAttemptAt = millis() - retryIntervalMs;
}

void publish(const Reading& reading) {
  const uint32_t now = millis();
  if (!windowStarted) {
    windowStartedAt = now;
    windowStarted = true;
  }
  const uint32_t elapsed = now - windowStartedAt;
  if (elapsed >= sampleIntervalMs) {
    // Закрываем предыдущее окно до добавления замера с новой отметкой времени.
    ++sequence;
    pending = prepareSample();
    window = {};
    windowStartedAt = now - elapsed % sampleIntervalMs;
  }

  window.temperatureBme.add(reading.temperatureBme);
  window.temperatureDs.add(reading.temperatureDs);
  window.humidity.add(reading.humidity);
  window.pressure.add(reading.pressureMmHg);
  if (reading.co2Valid) {
    window.co2.add(reading.co2Ppm);
  }

  // При сбое Wi-Fi сохраняем только последний готовый пакет до закрытия следующего окна.
  if (!pending || WiFi.status() != WL_CONNECTED || now - lastAttemptAt < retryIntervalMs) {
    return;
  }

  lastAttemptAt = now;
  const int status = sendSample();
  if (status == HTTP_CODE_NO_CONTENT) {
    pending = false;
#if METEO_ENABLE_SERIAL_LOG
  } else {
    Serial.print(F("Telemetry POST: "));
    Serial.println(status);
#endif
  }
}

}  // namespace telemetry
#endif  // METEO_ENABLE_WIFI
