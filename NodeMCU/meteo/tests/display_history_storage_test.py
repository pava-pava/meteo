"""Compile the production history storage with an in-memory LittleFS and flash."""
from pathlib import Path
from binascii import crc32
from struct import pack
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "NodeMCU/meteo/src/history"
FAKE_ARDUINO = r"""
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

class FakeEsp {
 public:
  bool erased = true;
  bool flashRead(uint32_t, uint32_t* words, size_t bytes) {
    std::memset(words, erased ? 0xff : 0x00, bytes);
    return true;
  }
};
extern FakeEsp ESP;
inline void yield() {}
"""
FAKE_FS = r"""
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

struct LittleFSConfig {
  explicit LittleFSConfig(bool enabled) : autoFormat(enabled) {}
  bool autoFormat;
};

class File {
 public:
  File() = default;
  File(std::vector<uint8_t>& bytes, size_t limit) : bytes(&bytes), limit(limit) {}
  explicit operator bool() const { return bytes != nullptr; }
  size_t size() const { return bytes->size(); }
  bool seek(uint32_t position) {
    if (position > size()) return false;
    offset = position;
    return true;
  }
  int read(uint8_t* result, size_t length) {
    const auto count = std::min(length, size() - offset);
    if (count) std::memcpy(result, bytes->data() + offset, count);
    offset += count;
    return count;
  }
  size_t write(const uint8_t* data, size_t length) {
    const auto count = std::min(length, limit - offset);
    bytes->insert(bytes->end(), data, data + count);
    offset += count;
    return count;
  }
  void close() { bytes = nullptr; }
 private:
  std::vector<uint8_t>* bytes = nullptr;
  size_t limit = 0, offset = 0;
};

class FakeFS {
 public:
  void setConfig(const LittleFSConfig& config) { autoFormat = config.autoFormat; }
  bool begin() { return mountable || (autoFormat && format()); }
  bool format() {
    ++formats;
    files.clear();
    mountable = true;
    return true;
  }
  File open(const char* path, const char* mode) {
    if (*mode == 'w') {
      ++writes;
      lastPath = path;
      auto& bytes = files[path];
      bytes.clear();
      return File(bytes, writeLimit);
    }
    const auto file = files.find(path);
    return file == files.end() ? File() : File(file->second, writeLimit);
  }
  std::map<std::string, std::vector<uint8_t>> files;
  std::string lastPath;
  int writes = 0, formats = 0;
  size_t writeLimit = SIZE_MAX;
  bool mountable = true, autoFormat = true;
};
extern FakeFS LittleFS;
"""
TEST = r"""
#include <Arduino.h>
#include <LittleFS.h>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iterator>
#include "display_history_storage.h"

FakeEsp ESP;
FakeFS LittleFS;

constexpr uint32_t step = 5 * 60 * 1000;
constexpr uint32_t hour = 12 * step;
constexpr uint32_t week = 168 * hour;

void checkSchedule() {
  LittleFS = {};
  DisplayHistory history;
  DisplayHistoryStorage storage;
  assert(storage.begin(history));
  history.record(UINT32_MAX - hour / 2, 600, 20, 42, 740);
  history.record(hour / 2 - 2, 600, 20, 42, 740);
  assert(!storage.saveIfDue(history));
  assert(LittleFS.writes == 0);
  history.record(hour / 2 - 1, 600, 20, 42, 740);
  assert(storage.saveIfDue(history));
  assert(!storage.saveIfDue(history) && LittleFS.writes == 1);
  history.record(hour / 2 - 1 + hour, 600, 20, 42, 740);
  assert(storage.saveIfDue(history));
  assert(LittleFS.writes == 2 && LittleFS.files.size() == 2);
  for (const auto& entry : LittleFS.files) assert(entry.second.size() == 232);
}

void checkRestore() {
  LittleFS = {};
  DisplayHistory original;
  DisplayHistoryStorage storage;
  assert(storage.begin(original));
  for (uint32_t t = 0; t <= week; t += step) {
    const float temperature = t == week - 24 * hour ? -12.7f : 20.0f;
    original.record(t, 600, temperature, 42, 740);
    storage.saveIfDue(original);
  }
  assert(LittleFS.writes == 168);
  DisplayHistory after;
  DisplayHistoryStorage restored;
  assert(restored.begin(after));
  const uint32_t newBoot = 127;
  const auto saved = after.record(newBoot, 600, 20, 42, 740);
  assert(saved.co2Day == 600 && saved.humidityDay == 42 && saved.pressureWeek == 740);
  assert(std::fabs(saved.temperatureYesterday - (-12.7f)) < 0.01f);
  const auto next = after.record(newBoot + step, 700, 21, 43, 741);
  const auto expected = original.record(week + step, 700, 21, 43, 741);
  assert(next.temperatureYesterday == saved.temperatureYesterday);
  assert(next.temperatureYesterday == expected.temperatureYesterday);
  assert(next.co2Day == expected.co2Day && next.pressureWeek == expected.pressureWeek);
  after.record(newBoot + hour - 1, 700, 21, 43, 741);
  assert(!restored.saveIfDue(after));
  const auto nextHour = after.record(newBoot + hour, 700, 21, 43, 741);
  assert(nextHour.temperatureYesterday == 20);
  assert(std::fabs(nextHour.co2Day - (23 * 600 + 667.0f) / 24) < 0.01f);
  assert(restored.saveIfDue(after));
}

void checkFallback(bool truncate) {
  LittleFS = {};
  DisplayHistory history;
  DisplayHistoryStorage storage;
  assert(storage.begin(history));
  history.record(0, 100, 19, 30, 740);
  history.record(hour, 200, 21, 40, 750);
  assert(storage.saveIfDue(history));
  const auto backup = LittleFS.lastPath;
  history.record(2 * hour, 300, 22, 50, 760);
  if (truncate) LittleFS.writeLimit = 100;
  assert(storage.saveIfDue(history) == !truncate);
  assert(!storage.saveIfDue(history));
  assert(LittleFS.lastPath != backup);
  if (!truncate) {
    auto& latest = LittleFS.files[LittleFS.lastPath];
    latest[latest.size() / 2] ^= 0x01;
  }
  LittleFS.writeLimit = SIZE_MAX;
  DisplayHistory after;
  DisplayHistoryStorage restored;
  assert(restored.begin(after));
  after.record(100, 300, 22, 50, 760);
  const auto daily = after.record(100 + 23 * hour, 300, 22, 50, 760);
  assert(daily.temperatureYesterday == 19);
  assert(daily.co2Day == 200);
  LittleFS.files[backup].clear();
  DisplayHistory fresh;
  DisplayHistoryStorage noHistory;
  assert(noHistory.begin(fresh));
  assert(std::isnan(fresh.record(0, 300, 22, 50, 760).co2Day));
  assert(!noHistory.saveIfDue(fresh));
}

void checkMount() {
  LittleFS = {};
  LittleFS.mountable = false;
  ESP.erased = false;
  DisplayHistory history;
  DisplayHistoryStorage storage;
  assert(!storage.begin(history) && LittleFS.formats == 0);
  history.record(0, 400, 22, 44, 747);
  history.record(hour, 400, 22, 44, 747);
  assert(!storage.saveIfDue(history) && LittleFS.writes == 0);
  ESP.erased = true;
  DisplayHistory fresh;
  DisplayHistoryStorage firstBoot;
  assert(firstBoot.begin(fresh) && LittleFS.formats == 1);
}

void checkLegacy(const char* fixture, size_t size) {
  LittleFS = {};
  std::ifstream input(fixture, std::ios::binary);
  assert(input);
  const std::string path = "/meteo-history-a.bin";
  auto& previous = LittleFS.files[path];
  previous.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  assert(previous.size() == size);
  DisplayHistory history;
  DisplayHistoryStorage storage;
  assert(storage.begin(history));
  const auto restored = history.record(0, 1000, 22, 42, 740);
  assert(size == 5782 ? restored.co2Day == 600 : std::isnan(restored.co2Day));
  assert(std::fabs(restored.temperatureYesterday + 12.7f) < 0.01f);
  assert(restored.humidityDay == 42 && restored.pressureWeek == 740);
  history.record(hour, 1000, 22, 42, 740);
  assert(storage.saveIfDue(history));
  assert(LittleFS.lastPath != path);
  assert(LittleFS.files[LittleFS.lastPath].size() == 232);
  DisplayHistory fresh;
  DisplayHistoryStorage reboot;
  assert(reboot.begin(fresh));
  fresh.record(100, NAN, NAN, NAN, NAN);
  assert(fresh.record(100 + 23 * hour, NAN, NAN, NAN, NAN).co2Day == 1000);
}

void checkPressureResume() {
  LittleFS = {};
  DisplayHistory history;
  DisplayHistoryStorage storage;
  assert(storage.begin(history));
  for (uint32_t t = 0; t <= week + 3 * hour; t += hour) {
    history.record(t, NAN, NAN, NAN, t < week ? 740 : 800);
  }
  assert(storage.saveIfDue(history));
  DisplayHistory after;
  DisplayHistoryStorage resumed;
  assert(resumed.begin(after));
  assert(after.record(0, NAN, NAN, NAN, 900).pressureWeek == 740);
  assert(after.record(hour, NAN, NAN, NAN, 900).pressureWeek == 740);
  assert(after.record(2 * hour, NAN, NAN, NAN, 900).pressureWeek == 740);
  const auto closed = after.record(3 * hour, NAN, NAN, NAN, NAN);
  assert(std::fabs(closed.pressureWeek - (27 * 740 + 850.0f) / 28) < 0.01f);
}

int main(int argc, char** argv) {
  assert(argc == 4);
  checkLegacy(argv[1], 5782);
  checkLegacy(argv[2], 460);
  checkLegacy(argv[3], 188);
  checkPressureResume();
  checkSchedule();
  checkRestore();
  checkFallback(true);
  checkFallback(false);
  checkMount();
}
"""

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "Arduino.h").write_text(FAKE_ARDUINO, encoding="utf-8")
        (work / "LittleFS.h").write_text(FAKE_FS, encoding="utf-8")
        (work / "flash_hal.h").write_text(
            "#define FS_PHYS_ADDR 0x300000u\n#define FS_PHYS_SIZE 1024000u\n", encoding="utf-8"
        )
        (work / "config.h").write_text(
            "#define METEO_ENABLE_DISPLAY 1\n#define METEO_TFT_HISTORY 1\n"
            "#define METEO_TFT_HISTORY_PERSIST 1\n#define METEO_ENABLE_SERIAL_LOG 0\n",
            encoding="utf-8",
        )
        test = work / "test.cpp"
        test.write_text(TEST, encoding="utf-8")
        exe = work / ("test.exe" if os.name == "nt" else "test")
        subprocess.run(
            ["g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
             "-I", str(work), "-I", str(SOURCE), "-I", str(ROOT / "shared/Meteo/src"),
             str(test), str(SOURCE / "display_history.cpp"),
             str(SOURCE / "display_history_storage.cpp"), "-o", str(exe)], check=True,
        )
        old = work / "legacy.bin"
        # A v1 snapshot from the end of one week, with five-minute measurements.
        completed = 2016
        daily = [(601, 1201, 421)] * 289
        daily[(completed - 288) % 289] = (601, 874, 421)
        legacy = pack("<III", 0x4F45544D, 1, completed)
        legacy += b"".join(pack("<HHH", *values) for values in daily)
        legacy += pack("<H", 7401) * 2016
        old.write_bytes(legacy + pack("<I", crc32(legacy)))
        previous = work / "v2.bin"
        hourly = [(1201, 421)] * 25
        hourly[(168 - 24) % 25] = (874, 421)
        compact = pack("<III", 0x4F45544D, 2, 168)
        compact += b"".join(pack("<HH", *values) for values in hourly)
        compact += pack("<H", 7401) * 168
        compact += pack("<IHH", 0, 0, 601)
        previous.write_bytes(compact + pack("<I", crc32(compact)))
        previous_six_hour = work / "v3.bin"
        compact = pack("<III", 0x4F45544D, 3, 168)
        compact += b"".join(pack("<HH", *values) for values in hourly)
        compact += pack("<H", 7401) * 28
        compact += pack("<IHHII", 0, 0, 601, 0, 0)
        previous_six_hour.write_bytes(compact + pack("<I", crc32(compact)))
        subprocess.run([str(exe), str(old), str(previous), str(previous_six_hour)], check=True)
        print("Hourly snapshot, fallback, reboot, and format guard passed")
