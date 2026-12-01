"""Exercise the actual firmware averaging with a fake clock and HTTP transport."""
import subprocess
import sys
import tempfile
from pathlib import Path

FIRMWARE = Path(__file__).resolve().parents[2] / "meteo/src"
HEADERS = {
    "config.h": """
#define METEO_ENABLE_WIFI 1
#define METEO_ENABLE_SERIAL_LOG 0
#define METEO_STATION_ID "test"
#define METEO_WIFI_SSID ""
#define METEO_WIFI_PASSWORD ""
#define METEO_ROUTER_URL ""
#define METEO_TOKEN ""
""",
    "Arduino.h": """
#include <cstdint>
extern uint32_t now;
inline uint32_t millis() { return now; }
struct { unsigned long random() { return 1; } } ESP;
#define F(text) text
""",
    "ESP8266WiFi.h": """
constexpr int WIFI_STA = 1, WL_CONNECTED = 3;
struct WiFiClient {};
struct {
  void persistent(bool) {}
  void mode(int) {}
  void setAutoReconnect(bool) {}
  void begin(const char*, const char*) {}
  int status() { return WL_CONNECTED; }
} WiFi;
""",
    "ESP8266HTTPClient.h": """
#include <string>
extern std::string posted;
constexpr int HTTP_CODE_NO_CONTENT = 204;
struct WiFiClient;
struct HTTPClient {
  bool begin(WiFiClient&, const char*) { return true; }
  void setTimeout(int) {}
  void setReuse(bool) {}
  void addHeader(const char*, const char*) {}
  int POST(const char* body) { posted = body; return HTTP_CODE_NO_CONTENT; }
  void end() {}
};
""",
}

TEST = r"""
#include <cassert>
#include "telemetry/telemetry.cpp"

uint32_t now;
std::string posted;
int main() {
  using telemetry::publish;
  telemetry::begin();
  publish({10, NAN, 40, 750, 400, true});
  now = 15000;
  publish({NAN, NAN, 60, 752, 401, true});
  assert(posted.empty());
  now = 30000;
  publish({90, 8, 10, 710, 900, true});
  assert(posted.find(R"("seq":1,"temp_bme_c":10.00,"temp_ds_c":null,"humidity_pct":50.00,"pressure_mmhg":751.0,"co2_ppm":401)") != std::string::npos);
  now = 60000;
  publish({1, 1, 1, 1, 1, false});
  assert(posted.find(R"("seq":2,"temp_bme_c":90.00,"temp_ds_c":8.00,"humidity_pct":10.00,"pressure_mmhg":710.0,"co2_ppm":900)") != std::string::npos);
}
"""


def main():
    compiler = sys.argv[1] if len(sys.argv) > 1 else "g++"
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for name, contents in HEADERS.items():
            (root / name).write_text(contents, encoding="utf-8")
        (root / "telemetry").mkdir()
        for name in ("telemetry.cpp", "telemetry.h"):
            (root / "telemetry" / name).write_bytes((FIRMWARE / "telemetry" / name).read_bytes())
        (root / "test.cpp").write_text(TEST, encoding="utf-8")
        executable = root / "firmware-average.exe"
        subprocess.run([compiler, "-std=c++11", "-I", str(root), str(root / "test.cpp"),
                        "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)
    print("Verified channel averages, null, CO2 rounding and the 30-second boundary.")


if __name__ == "__main__":
    main()
