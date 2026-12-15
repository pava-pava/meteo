#include <config.h>

#if METEO_ENABLE_DISPLAY && METEO_TFT_HISTORY && METEO_TFT_HISTORY_PERSIST
#include "display_history_storage.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <flash_hal.h>

#include <algorithm>

namespace {
constexpr const char* paths[] = {"/meteo-history-a.bin", "/meteo-history-b.bin"};
constexpr uint32_t magic = 0x4F45544D;  // METO
constexpr uint32_t version = 4;
constexpr uint32_t legacyPerHour = 12;

struct Header {
  uint32_t magic;
  uint32_t version;
  uint32_t completedBuckets;
};
static_assert(sizeof(Header) == 12, "Unexpected history file header size");

struct LegacyDaily {
  uint16_t co2;
  uint16_t temperature;
  uint16_t humidity;
};
static_assert(sizeof(LegacyDaily) == 6, "Unexpected legacy history record size");

struct PackedMean {
  uint32_t sum = 0;
  uint16_t count = 0;

  void add(uint16_t value) {
    if (value) {
      sum += value - 1;
      ++count;
    }
  }

  uint16_t packed() const {
    return count ? (sum + count / 2) / count + 1 : 0;
  }
};

uint32_t crc32(uint32_t crc, const void* input, size_t size) {
  const auto* data = static_cast<const uint8_t*>(input);
  while (size--) {
    crc ^= *data++;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320u : 0u);
    }
  }
  return crc;
}

bool readBytes(File& file, void* value, size_t size) {
  return file.read(static_cast<uint8_t*>(value), size) == static_cast<int>(size);
}

bool writeBytes(File& file, const void* value, size_t size) {
  return file.write(static_cast<const uint8_t*>(value), size) == size;
}

bool readHeader(File& file, Header& header, uint32_t format, size_t payloadSize) {
  return file && file.size() == sizeof(header) + payloadSize + sizeof(uint32_t) &&
         readBytes(file, &header, sizeof(header)) &&
         header.magic == magic && header.version == format && header.completedBuckets != 0;
}

bool checkCrc(File& file, uint32_t crc) {
  uint32_t stored = 0;
  return readBytes(file, &stored, sizeof(stored)) && stored == (crc ^ UINT32_MAX);
}

bool checkLegacyCrc(File& file, const Header& header, size_t remaining) {
  uint8_t scratch[256];
  uint32_t crc = crc32(UINT32_MAX, &header, sizeof(header));
  while (remaining) {
    const size_t count = std::min(sizeof(scratch), remaining);
    if (!readBytes(file, scratch, count)) {
      return false;
    }
    crc = crc32(crc, scratch, count);
    remaining -= count;
  }
  return checkCrc(file, crc);
}

template <typename T>
bool readLegacyHour(File& file, size_t start, uint32_t slots, uint32_t hour,
                    uint32_t oldest, T (&samples)[legacyPerHour]) {
  const uint32_t first = hour * legacyPerHour;
  const uint32_t end = first + legacyPerHour;
  for (uint32_t bucket = std::max(first, oldest); bucket < end;) {
    const uint32_t index = bucket % slots;
    const uint32_t count = std::min(end - bucket, slots - index);
    if (!file.seek(start + index * sizeof(T)) ||
        !readBytes(file, samples + (bucket - first), count * sizeof(T))) {
      return false;
    }
    bucket += count;
  }
  return true;
}

bool erasedPartition() {
  uint32_t words[128];
  for (uint32_t offset = 0; offset < FS_PHYS_SIZE; offset += sizeof(words)) {
    if (!ESP.flashRead(FS_PHYS_ADDR + offset, words, sizeof(words))) {
      return false;
    }
    for (auto word : words) {
      if (word != UINT32_MAX) {
        return false;
      }
    }
    if (offset % 4096 == 0) {
      yield();
    }
  }
  return true;
}
}

uint32_t DisplayHistoryStorage::readSlot(int slot, DisplayHistory* destination) {
  auto file = LittleFS.open(paths[slot], "r");
  Header header{};
  DisplayHistory::Snapshot snapshot{};
  struct PreviousSnapshot {
    DisplayHistory::Hourly daily[DisplayHistory::day + 1];
    uint16_t pressure[DisplayHistory::week];
    uint32_t oldCo2[2];
  };
  struct PreviousSixHourSnapshot {
    DisplayHistory::Hourly daily[DisplayHistory::day + 1];
    uint16_t pressure[DisplayHistory::pressureSlots];
    uint32_t oldCo2[2];
    uint32_t pressureSum;
    uint32_t pressureCount;
  };
  static_assert(sizeof(PreviousSnapshot) == 444, "Unexpected v2 history snapshot size");
  static_assert(sizeof(PreviousSixHourSnapshot) == 172, "Unexpected v3 history snapshot size");
  if (file && file.size() == sizeof(Header) + sizeof(PreviousSixHourSnapshot) + sizeof(uint32_t)) {
    PreviousSixHourSnapshot previous{};
    if (!readHeader(file, header, 3, sizeof(previous)) || !readBytes(file, &previous, sizeof(previous))) {
      return 0;
    }
    const uint32_t crc = crc32(UINT32_MAX, &header, sizeof(header));
    if (!checkCrc(file, crc32(crc, &previous, sizeof(previous)))) {
      return 0;
    }
    if (destination) {
      std::copy_n(previous.daily, DisplayHistory::day + 1, snapshot.daily);
      std::copy_n(previous.pressure, DisplayHistory::pressureSlots, snapshot.pressure);
      snapshot.pressureSum = previous.pressureSum;
      snapshot.pressureCount = previous.pressureCount;
      snapshot.co2StartHour = header.completedBuckets;
      destination->saved_ = snapshot;
    }
    return header.completedBuckets;
  }
  if (file && file.size() == sizeof(Header) + sizeof(PreviousSnapshot) + sizeof(uint32_t)) {
    PreviousSnapshot previous{};
    if (!readHeader(file, header, 2, sizeof(previous)) || !readBytes(file, &previous, sizeof(previous))) {
      return 0;
    }
    const uint32_t crc = crc32(UINT32_MAX, &header, sizeof(header));
    if (!checkCrc(file, crc32(crc, &previous, sizeof(previous)))) {
      return 0;
    }
    if (destination) {
      std::copy_n(previous.daily, DisplayHistory::day + 1, snapshot.daily);
      snapshot.co2StartHour = header.completedBuckets;
      const uint32_t hours = header.completedBuckets;
      const uint32_t oldest = hours > DisplayHistory::week ? hours - DisplayHistory::week : 0;
      for (uint32_t hour = oldest; hour < hours; ++hour) {
        snapshot.closePressure(hour, hour + 1, previous.pressure[hour % DisplayHistory::week]);
      }
      destination->saved_ = snapshot;
    }
    return header.completedBuckets;
  }
  if (!readHeader(file, header, version, sizeof(snapshot)) || !readBytes(file, &snapshot, sizeof(snapshot))) {
    return 0;
  }
  uint32_t crc = crc32(UINT32_MAX, &header, sizeof(header));
  if (!checkCrc(file, crc32(crc, &snapshot, sizeof(snapshot)))) {
    return 0;
  }
  if (destination) {
    destination->saved_ = snapshot;
  }
  return header.completedBuckets;
}

uint32_t DisplayHistoryStorage::readLegacySlot(int slot, DisplayHistory* destination) {
  constexpr uint32_t day = DisplayHistory::day;
  constexpr uint32_t week = DisplayHistory::week;
  constexpr uint32_t dailySlots = day * legacyPerHour + 1;
  constexpr uint32_t pressureSlots = week * legacyPerHour;
  constexpr size_t dailySize = dailySlots * sizeof(LegacyDaily);
  constexpr size_t payloadSize = dailySize + pressureSlots * sizeof(uint16_t);
  auto file = LittleFS.open(paths[slot], "r");
  Header header{};
  if (!readHeader(file, header, 1, payloadSize) || !checkLegacyCrc(file, header, payloadSize)) {
    return 0;
  }
  if (!destination) {
    return header.completedBuckets;
  }

  const uint32_t bucket = header.completedBuckets;
  const uint32_t hours = bucket / legacyPerHour;
  DisplayHistory::Snapshot snapshot{};
  const uint32_t oldestDaily = bucket > dailySlots ? bucket - dailySlots : 0;
  const uint32_t oldestPressure = bucket > pressureSlots ? bucket - pressureSlots : 0;
  snapshot.co2StartHour = (oldestDaily + legacyPerHour - 1) / legacyPerHour;
  for (uint32_t hour = oldestDaily / legacyPerHour; hour < hours; ++hour) {
    LegacyDaily samples[legacyPerHour]{};
    if (!readLegacyHour(file, sizeof(header), dailySlots, hour, oldestDaily, samples)) {
      return 0;
    }
    PackedMean co2, humidity;
    uint16_t temperature = 0;
    for (const auto& sample : samples) {
      co2.add(sample.co2);
      humidity.add(sample.humidity);
      if (!temperature) {
        temperature = sample.temperature;
      }
    }
    snapshot.daily[hour % (day + 1)] = {temperature, humidity.packed()};
    if (hours - hour <= day && hour >= snapshot.co2StartHour) {
      snapshot.co2[hour % day] = co2.packed();
    }
  }
  for (uint32_t hour = hours > week ? hours - week : 0; hour < hours; ++hour) {
    uint16_t samples[legacyPerHour]{};
    if (!readLegacyHour(file, sizeof(header) + dailySize, pressureSlots, hour, oldestPressure, samples)) {
      return 0;
    }
    PackedMean pressure;
    for (auto sample : samples) {
      pressure.add(sample);
    }
    snapshot.closePressure(hour, hour + 1, pressure.packed());
    yield();
  }
  destination->saved_ = snapshot;
  return hours;
}

bool DisplayHistoryStorage::begin(DisplayHistory& history) {
  LittleFS.setConfig(LittleFSConfig(false));
  mounted_ = LittleFS.begin();
  // Форматируем только стертый раздел при первом запуске.
  if (!mounted_ && erasedPartition()) {
    mounted_ = LittleFS.format() && LittleFS.begin();
  }
  if (!mounted_) {
    return false;
  }

  uint32_t restored = 0;
  // Сначала проверяем часовые форматы, затем пятиминутный снимок.
  for (auto read : {readSlot, readLegacySlot}) {
    const uint32_t a = read(0, nullptr);
    const uint32_t b = read(1, nullptr);
    if (!a && !b) {
      continue;
    }
    activeSlot_ = b > a ? 1 : 0;
    restored = read(activeSlot_, &history);
    if (!restored) {
      activeSlot_ = 1 - activeSlot_;
      restored = read(activeSlot_, &history);
    }
    if (restored) {
      break;
    }
    activeSlot_ = -1;
  }
  lastAttemptBucket_ = restored;
  history.currentBucket_ = restored;
  // Продолжаем шкалу от последнего завершённого интервала после включения платы.
  history.elapsedMs_ = static_cast<uint64_t>(restored) * DisplayHistory::bucketMs;
  history.refreshComparison();
  return true;
}

bool DisplayHistoryStorage::saveIfDue(const DisplayHistory& history) {
  const auto current = history.currentBucket_;
  if (!mounted_ || current == lastAttemptBucket_) {
    return false;
  }
  lastAttemptBucket_ = current;

  const int slot = activeSlot_ == 0 ? 1 : 0;
  const Header header{magic, version, current};
  const auto& snapshot = history.saved_;
  uint32_t crc = crc32(UINT32_MAX, &header, sizeof(header));
  crc = crc32(crc, &snapshot, sizeof(snapshot)) ^ UINT32_MAX;

  auto file = LittleFS.open(paths[slot], "w");
  const bool written = file &&
      writeBytes(file, &header, sizeof(header)) &&
      writeBytes(file, &snapshot, sizeof(snapshot)) &&
      writeBytes(file, &crc, sizeof(crc));
  file.close();
  if (written && readSlot(slot) == current) {
    activeSlot_ = slot;
    return true;
  }
#if METEO_ENABLE_SERIAL_LOG
  Serial.println(F("Meteo history: snapshot write failed"));
#endif
  return false;
}
#endif
