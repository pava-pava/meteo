#include "display_history.h"

#include <cassert>
#include <cmath>
#include <cstdint>

namespace {
constexpr uint32_t hour = 3600000;
constexpr uint32_t day = 24 * hour;
constexpr uint32_t week = 7 * day;

void checkWindows() {
  DisplayHistory history;
  auto record = [&](uint32_t t, float co2, float temperature, float humidity, float pressure) {
    return history.record(t, co2, temperature, humidity, pressure);
  };
  auto first = record(0, 600, 21.8f, 20, 740);
  assert(std::isnan(first.co2Day) && std::isnan(first.temperatureYesterday));
  assert(std::isnan(first.humidityDay) && std::isnan(first.pressureWeek));
  record(1000, 800, 29, 40, 750);
  record(2000, NAN, NAN, NAN, NAN);
  record(hour, 1100, 23.4f, 60, 755);
  auto early = record(day - 1, NAN, NAN, NAN, NAN);
  assert(std::isnan(early.co2Day));
  auto daily = record(day, 2000, 26, 90, 800);
  assert(daily.co2Day == 900 && daily.humidityDay == 45);
  assert(std::fabs(daily.temperatureYesterday - 21.8f) < 0.01f);
  assert(std::isnan(daily.pressureWeek));
  auto next = record(day + hour, NAN, NAN, NAN, NAN);
  assert(next.co2Day == 1550 && next.humidityDay == 75);
  assert(std::fabs(next.temperatureYesterday - 23.4f) < 0.01f);
  auto gap = record(day + 2 * hour, NAN, NAN, NAN, NAN);
  assert(std::isnan(gap.temperatureYesterday));
  assert(gap.co2Day == 2000);
  assert(record(2 * day, NAN, NAN, NAN, NAN).co2Day == 2000);
  assert(std::isnan(record(3 * day, NAN, NAN, NAN, NAN).co2Day));
  auto weekly = record(week, NAN, NAN, NAN, NAN);
  assert(std::fabs(weekly.pressureWeek - 775.0f) < 0.01f);
  assert(record(week + hour, NAN, NAN, NAN, NAN).pressureWeek == 775);
  assert(record(week + 6 * hour, NAN, NAN, NAN, NAN).pressureWeek == 800);
  auto reset = record(2 * week + 2 * hour, NAN, NAN, NAN, NAN);
  assert(std::isnan(reset.pressureWeek));
}

void checkMillisWrap() {
  DisplayHistory history;
  constexpr uint32_t boot = UINT32_MAX - hour / 2;
  history.record(boot, 500, -0.5f, 0, 740);
  history.record(boot + hour, 700, 0, 20, 750);
  auto result = history.record(boot + day, 900, 12, 100, 760);
  assert(result.co2Day == 600 && result.humidityDay == 10);
  assert(result.temperatureYesterday == -0.5f);
}
}

int main() {
  checkWindows();
  checkMillisWrap();
}
