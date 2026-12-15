#pragma once

struct DisplayComparison {
  float co2Day;
  float temperatureYesterday;
  float humidityDay;
  float pressureWeek;
};

void updateDisplayHistory(int co2, bool co2Valid, const DisplayComparison& comparison);
void initDisplay();
void updateDisplay(int co2, bool co2Valid, float temperature, float humidity,
                   float pressureMmHg);
