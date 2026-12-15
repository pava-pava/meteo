#include "display_history.h"

namespace {
uint16_t pack(float value, float scale) {
  return static_cast<uint16_t>(std::lround(value * scale) + 1);
}

float unpack(uint16_t value, float scale) {
  return value == 0 ? NAN : (value - 1) / scale;
}

struct WindowAverage {
  uint32_t sum = 0;
  uint32_t count = 0;

  void add(uint16_t value) {
    if (value) {
      sum += value - 1;
      ++count;
    }
  }

  float value(float scale) const {
    return count ? static_cast<float>(sum) / count / scale : NAN;
  }
};
}

void DisplayHistory::Average::add(float value, float maximum) {
  if (value >= 0 && value <= maximum) {
    sum += value;
    ++count;
  }
}

uint16_t DisplayHistory::Average::pack(float scale) const {
  return count ? ::pack(sum / count, scale) : 0;
}

void DisplayHistory::Snapshot::closePressure(uint32_t hour, uint32_t nextHour, uint16_t value) {
  if (value) {
    pressureSum += value - 1;
    ++pressureCount;
  }
  const uint32_t block = hour / pressureHours;
  const uint32_t nextBlock = nextHour / pressureHours;
  if (nextBlock == block) {
    return;
  }
  pressure[block % pressureSlots] = pressureCount
      ? (pressureSum + pressureCount / 2) / pressureCount + 1 : 0;
  pressureSum = 0;
  pressureCount = 0;
  const uint32_t first = nextBlock - block > pressureSlots ? nextBlock - pressureSlots : block + 1;
  for (uint32_t slot = first; slot < nextBlock; ++slot) {
    pressure[slot % pressureSlots] = 0;
  }
}

void DisplayHistory::closeBucket(uint32_t nextBucket) {
  saved_.daily[currentBucket_ % (day + 1)] = {temperature_, humidity_.pack(10)};
  saved_.closePressure(currentBucket_, nextBucket, pressureAverage_.pack(10));

  saved_.co2[currentBucket_ % day] = co2_.pack(1);
  // После длинного перерыва очищаем не больше одного оборота кольца.
  const uint32_t first = nextBucket - currentBucket_ > day + 1
                             ? nextBucket - (day + 1) : currentBucket_ + 1;
  for (uint32_t bucket = first; bucket < nextBucket; ++bucket) {
    saved_.daily[bucket % (day + 1)] = {};
    saved_.co2[bucket % day] = 0;
  }
  currentBucket_ = nextBucket;
  co2_ = {};
  humidity_ = {};
  pressureAverage_ = {};
  temperature_ = 0;
  refreshComparison();
}

void DisplayHistory::refreshComparison() {
  const uint32_t nextBucket = currentBucket_;
  if (nextBucket - saved_.co2StartHour >= day) {
    WindowAverage co2;
    for (auto sample : saved_.co2) {
      co2.add(sample);
    }
    comparison_.co2Day = co2.value(1);
  }
  if (nextBucket >= day) {
    WindowAverage humidity;
    for (uint32_t bucket = nextBucket - day; bucket < nextBucket; ++bucket) {
      humidity.add(saved_.daily[bucket % (day + 1)].humidity);
    }
    comparison_.humidityDay = humidity.value(10);
    comparison_.temperatureYesterday =
        unpack(saved_.daily[(nextBucket - day) % (day + 1)].temperature, 10) - 100;
  }
  if (nextBucket >= week) {
    WindowAverage pressure;
    for (auto sample : saved_.pressure) {
      pressure.add(sample);
    }
    comparison_.pressureWeek = pressure.value(10);
  }
}

const DisplayComparison& DisplayHistory::record(uint32_t now, float co2, float temperature,
                                                float humidity, float pressure) {
  if (started_) {
    elapsedMs_ += now - previousMs_;
  }
  started_ = true;
  previousMs_ = now;
  const uint32_t bucket = elapsedMs_ / bucketMs;
  if (bucket != currentBucket_) {
    closeBucket(bucket);
  }

  co2_.add(co2, 65534);
  humidity_.add(humidity, 100);
  pressureAverage_.add(pressure, 1500);
  // Первый действительный замер за час используется для сравнения с температурой вчера.
  if (temperature_ == 0 && temperature >= -100 && temperature <= 200) {
    temperature_ = pack(temperature + 100, 10);
  }
  return comparison_;
}
