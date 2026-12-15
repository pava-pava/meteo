#pragma once

#include <display/display.h>

#include <cmath>
#include <cstdint>

class DisplayHistory {
 public:
  const DisplayComparison& record(uint32_t now, float co2, float temperature,
                                  float humidity, float pressure);

 private:
  friend class DisplayHistoryStorage;

  static constexpr uint32_t bucketMs = 60 * 60 * 1000;
  static constexpr uint32_t day = 24;
  static constexpr uint32_t week = 7 * day;
  static constexpr uint32_t pressureHours = 6;
  static constexpr uint32_t pressureSlots = week / pressureHours;

  struct Average {
    float sum = 0;
    uint16_t count = 0;

    void add(float value, float maximum);
    uint16_t pack(float scale) const;
  };

  struct Hourly {
    uint16_t temperature;
    uint16_t humidity;
  };

  struct Snapshot {
    // Ноль в кольцевых буферах означает, что измерений за час не было.
    Hourly daily[day + 1];
    uint16_t pressure[pressureSlots];
    uint16_t co2[day];
    uint32_t co2StartHour;
    uint32_t pressureSum;
    uint32_t pressureCount;

    void closePressure(uint32_t hour, uint32_t nextHour, uint16_t value);
  };
  static_assert(sizeof(Snapshot) == 216, "Unexpected history snapshot size");
  Snapshot saved_{};
  Average co2_, humidity_, pressureAverage_;
  uint16_t temperature_ = 0;
  DisplayComparison comparison_{NAN, NAN, NAN, NAN};
  uint64_t elapsedMs_ = 0;
  uint32_t previousMs_ = 0;
  uint32_t currentBucket_ = 0;
  bool started_ = false;

  void closeBucket(uint32_t nextBucket);
  void refreshComparison();
};
