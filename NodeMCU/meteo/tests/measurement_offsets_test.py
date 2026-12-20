"""Check NodeMCU measurement adjustments with zero and nonzero offsets."""
from pathlib import Path
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "NodeMCU/meteo/src"
PROGRAM = r"""
#include "measurement_offsets.h"
#include <cassert>
#include <cmath>

struct Co2Reading {
  int ppm;
  bool valid;
};

int main() {
  const auto weather = measurement::adjustWeather({22.5f, 750.f, 42.f});
  assert(weather.temperature == 22.5f + METEO_BME280_TEMP_OFFSET_C);
  assert(weather.pressureMmHg == 750.f + METEO_BME280_PRESSURE_OFFSET_MMHG);
  assert(weather.humidity == 42.f + METEO_BME280_HUMIDITY_OFFSET_PCT);
  assert(measurement::adjustDsTemperature(-10.f) == -10.f + METEO_DS18B20_TEMP_OFFSET_C);

  const auto co2 = measurement::adjustCo2(Co2Reading{600, true});
  assert(co2.valid && co2.ppm == 600 + METEO_CO2_OFFSET_PPM);
  const auto missing = measurement::adjustCo2(Co2Reading{600, false});
  assert(!missing.valid && missing.ppm == 600);
  assert(!measurement::adjustCo2(Co2Reading{66000, true}).valid);
  const auto noWeather = measurement::adjustWeather({NAN, NAN, NAN});
  assert(std::isnan(noWeather.temperature) && std::isnan(noWeather.pressureMmHg) &&
         std::isnan(noWeather.humidity));
  assert(std::isnan(measurement::adjustDsTemperature(NAN)));
  if (METEO_CO2_OFFSET_PPM < 0) {
    assert(!measurement::adjustCo2(Co2Reading{10, true}).valid);
  }
  if (METEO_BME280_HUMIDITY_OFFSET_PCT > 0) {
    assert(std::isnan(measurement::adjustWeather({0, 0, 100}).humidity));
  }
}
"""
OFFSETS = {
    "METEO_BME280_TEMP_OFFSET_C": "-1.25f",
    "METEO_BME280_PRESSURE_OFFSET_MMHG": "-2.f",
    "METEO_BME280_HUMIDITY_OFFSET_PCT": "3.5f",
    "METEO_DS18B20_TEMP_OFFSET_C": "0.5f",
    "METEO_CO2_OFFSET_PPM": "-40",
}

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        cpp = work / "test.cpp"
        exe = work / ("test.exe" if os.name == "nt" else "test")
        cpp.write_text(PROGRAM, encoding="utf-8")
        for enabled in (False, True):
            config = "".join(
                f"#define {name} {value if enabled else '0'}\n"
                for name, value in OFFSETS.items()
            )
            (work / "config.h").write_text(config, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                 "-I", str(work), "-I", str(SOURCE), "-I", str(ROOT / "shared/Meteo/src"),
                 str(cpp), "-o", str(exe)], check=True,
            )
            subprocess.run([str(exe)], check=True)
        print("Measurement offsets passed with zero and nonzero adjustments")
