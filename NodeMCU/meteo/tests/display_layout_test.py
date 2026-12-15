"""Run the NodeMCU display code against a pixel buffer with the real TFT glyphs."""
from pathlib import Path
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "shared/Meteo/src/display"
PROGRAM = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

#define PROGMEM
#define pgm_read_byte(p) (*(p))
struct GFXglyph {
  uint16_t bitmapOffset;
  uint8_t width, height, xAdvance;
  int8_t xOffset, yOffset;
};
struct GFXfont {
  uint8_t* bitmap;
  GFXglyph* glyph;
  uint16_t first, last;
  uint8_t yAdvance;
};

class Adafruit_GFX {
 public:
  void setFont(const GFXfont* f) { font = f; }
  void setTextSize(int s) { scale = s; }
  void setTextWrap(bool) {}
  void setCursor(int x, int y) { cursorX = x; cursorY = y; }
  void setTextColor(uint16_t c) { color = c; }
  void getTextBounds(const char* text, int x, int y, int16_t* left, int16_t* top,
                     uint16_t* width, uint16_t* height) const {
    *top = 0;
    *height = 8 * scale;
    if (!font) {
      *left = x;
      *width = std::strlen(text) * 6 * scale;
      return;
    }
    int lo = 32767, hi = -32768, upper = 32767, lower = -32768;
    for (auto c = text; *c; ++c) {
      const auto& g = font->glyph[*c - font->first];
      lo = std::min(lo, x + g.xOffset * scale);
      hi = std::max(hi, x + (g.xOffset + g.width) * scale);
      upper = std::min(upper, y + g.yOffset * scale);
      lower = std::max(lower, y + (g.yOffset + g.height) * scale);
      x += g.xAdvance * scale;
    }
    *left = lo;
    *width = hi - lo;
    *top = upper;
    *height = lower - upper;
  }
  void print(const char* text) {
    for (; *text; ++text) {
      if (!font) {
        for (int y = 0; y < 7; ++y) drawPixel(cursorX, cursorY + y, color);
        cursorX += 6 * scale;
        continue;
      }
      const auto& g = font->glyph[*text - font->first];
      assert(scale == 1);
      for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x) {
          const int bit = y * g.width + x;
          if (font->bitmap[g.bitmapOffset + bit / 8] & (0x80 >> (bit % 8)))
            drawPixel(cursorX + g.xOffset + x, cursorY + g.yOffset + y, color);
        }
      cursorX += g.xAdvance;
    }
  }
  void drawBitmap(int x, int y, const uint8_t* data, int w, int h, uint16_t c) {
    for (int dy = 0; dy < h; ++dy)
      for (int dx = 0; dx < w; ++dx)
        if (data[dy * ((w + 7) / 8) + dx / 8] & (0x80 >> (dx % 8)))
          drawPixel(x + dx, y + dy, c);
  }
  virtual void drawPixel(int, int, uint16_t) = 0;
 private:
  const GFXfont* font = nullptr;
  int scale = 1, cursorX = 0, cursorY = 0;
  uint16_t color = 0;
};

class GFXcanvas1 : public Adafruit_GFX {
 public:
  GFXcanvas1(int w, int h) : stride((w + 7) / 8), buffer(stride * h) {}
  uint8_t* getBuffer() { return buffer.data(); }
  void fillScreen(int) { std::fill(buffer.begin(), buffer.end(), 0); }
  void drawPixel(int x, int y, uint16_t c) override {
    assert(x >= 0 && x < stride * 8 && y >= 0 && y < int(buffer.size()) / stride);
    if (c) buffer[y * stride + x / 8] |= 0x80 >> (x % 8);
  }
 private:
  int stride;
  std::vector<uint8_t> buffer;
};

#define ILI9341_MADCTL 0x36
class Adafruit_ILI9341 : public Adafruit_GFX {
 public:
  Adafruit_ILI9341(int, int, int) {}
  void begin() {}
  virtual void setRotation(uint8_t) {}
  void sendCommand(uint8_t, const uint8_t*, int) {}
  int width() const { return _width; }
  int height() const { return _height; }
  void fillScreen(uint16_t c) { pixels.assign(width()*height(), c); }
  void drawPixel(int x, int y, uint16_t c) override {
    assert(x >= 0 && x < width() && y >= 0 && y < height());
    pixels[y * width() + x] = c;
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    for (int dy = 0; dy < h; ++dy) drawFastHLine(x, y + dy, w, c);
  }
  void drawFastHLine(int x, int y, int w, uint16_t c) {
    for (int i = 0; i < w; ++i) drawPixel(x+i, y, c);
  }
  void drawFastVLine(int x, int y, int h, uint16_t c) {
    for (int i = 0; i < h; ++i) drawPixel(x, y+i, c);
  }
  void drawLine(int x, int y, int, int, uint16_t c) { drawPixel(x, y, c); }
  void startWrite() {}
  void endWrite() {}
  void setAddrWindow(int x, int y, int w, int h) {
    assert(x >= 0 && y >= 0 && x+w <= width() && y+h <= height());
    writeX = x;
    writeY = y;
    ++writes;
  }
  void writePixels(const uint16_t* row, int w) {
    for (int x = 0; x < w; ++x) drawPixel(writeX+x, writeY, row[x]);
    ++writeY;
  }
  std::vector<uint16_t> pixels;
  int writes = 0;
 protected:
  int _width = 320, _height = 240;
 private:
  int writeX = 0, writeY = 0;
};

#include "display.cpp"

bool hasInk(int x, int y, int w, int h, uint16_t ink) {
  for (int row = y; row < y+h; ++row)
    for (int col = x; col < x+w; ++col)
      if (tft.pixels[row*tft.width()+col] == ink) return true;
  return false;
}

void checkUnits(const DisplayField& field, const char* text, int unitWidth,
                int firstLine, int lines) {
  assert(strcmp(field.previous, text) == 0);
  int right = field.x;
  for (int x = field.x; x < field.x+field.width; ++x)
    if (hasInk(x, field.y, 1, field.height, valueColor)) right = x+1;
  assert(right > field.x);
  constexpr int expectedGap = 8;
  assert(!hasInk(field.x, field.y, right-field.x+expectedGap, field.height, labelColor));
  assert(right+expectedGap+unitWidth <= field.x+field.width);
  for (int n = 0; n < lines; ++n)
    assert(hasInk(right+expectedGap, firstLine + n*13, unitWidth, 11, labelColor));
}

#if METEO_TFT_HISTORY
void checkDelta(int co2, float average, const char* expected) {
  updateDisplayHistory(co2, true, {average, NAN, NAN, NAN});
  const auto& field = co2DeltaField;
  assert(field.style.font == historyStyle.font && field.compactStyle.font == historyStyle.font);
  assert(strcmp(field.previous, expected) == 0);

  int16_t left, top;
  uint16_t width, height;
  valueCanvas.setFont(field.style.font);
  valueCanvas.setTextSize(field.style.scale);
  valueCanvas.getTextBounds(expected, 0, field.baseline, &left, &top, &width, &height);
  assert(width <= field.width && top >= field.y && top + height <= field.y + field.height);
  assert(hasInk(field.x, field.y, 7, field.height, valueColor));
  assert(hasInk(field.x + width - 1, field.y, 1, field.height, valueColor));
  if (expected[0] == '+') {
    // At the left edge, the plus has ink both above and below its horizontal stroke.
    assert(hasInk(field.x, field.baseline - 8, 7, 3, valueColor));
    assert(hasInk(field.x, field.baseline - 4, 7, 3, valueColor));
  }
}
#endif

int main() {
  initDisplay();
  updateDisplay(1050, true, -12.7f, 100, 750);
  checkUnits(temperatureField, "-12,7", 14, temperatureField.baseline-11, 1);
  checkUnits(humidityField, "100", 11, humidityField.baseline-11, 1);
  checkUnits(pressureField, "750", 18, pressureField.baseline-30, 3);
#if METEO_TFT_HISTORY
  checkDelta(1050, 830, "+220");
  checkDelta(65534, 0, "+65534");
  checkDelta(0, 65534, "-65534");
  checkDelta(830, 830, "0");
  updateDisplayHistory(1050, true, {830, -14.2f, 45, 749});
  assert(strcmp(temperatureHistoryField.previous, "-14,2") == 0);
  assert(temperatureHistoryField.x == temperatureField.x);
  assert(humidityHistoryField.x == humidityField.x);
  assert(pressureHistoryField.x == pressureField.x);
  assert(temperatureHistoryField.y >= temperatureField.y+temperatureField.height+10);
  assert(co2AverageField.x == (tft.width() == 320 ? co2DeltaField.x-14 : 92));
#endif

  updateDisplay(1050, true, -55.0f, 48, 1500);
  checkUnits(temperatureField, "-55,0", 14, temperatureField.baseline-11, 1);
  checkUnits(pressureField, "1500", 18, pressureField.baseline-30, 3);
  updateDisplay(1050, true, NAN, NAN, NAN);
  assert(strcmp(temperatureField.previous, "--") == 0);
  assert(!hasInk(temperatureField.x, temperatureField.y,
                 temperatureField.width, temperatureField.height, labelColor));
  updateDisplay(620, true, 0.1f, 5, 99);
  const auto updated = tft.pixels;
  const int writes = tft.writes;
  updateDisplay(620, true, 0.1f, 5, 99);
  assert(tft.writes == writes);
  initDisplay();
  updateDisplay(620, true, 0.1f, 5, 99);
#if METEO_TFT_HISTORY
  updateDisplayHistory(1050, true, {830, -14.2f, 45, 749});
#endif
  assert(tft.pixels == updated);
}
"""

CONFIG = """
#define METEO_ENABLE_DISPLAY 1
#define METEO_TFT_BUFFERED 1
#define METEO_TFT_HARDWARE_SPI 1
#define METEO_TFT_CS_PIN 1
#define METEO_TFT_DC_PIN 2
#define METEO_TFT_RST_PIN 3
#define METEO_TFT_BGR 0
"""


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "config.h").write_text(CONFIG, encoding="utf-8")
        for name in ("Arduino.h", "Adafruit_GFX.h", "Adafruit_ILI9341.h"):
            (work / name).touch()
        cpp = work / "display_layout.cpp"
        exe = work / ("display_layout.exe" if os.name == "nt" else "display_layout")
        cpp.write_text(PROGRAM, encoding="utf-8")
        for rotation, history in ((0, 1), (1, 1), (0, 0)):
            subprocess.run(
                ["g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                 "-DARDUINO_ARCH_ESP8266", f"-DMETEO_TFT_ROTATION={rotation}",
                 f"-DMETEO_TFT_HISTORY={history}", "-I", str(work), "-I", str(SOURCE),
                 str(cpp), "-o", str(exe)], check=True,
            )
            subprocess.run([str(exe)], check=True)
            print(f"Display layout passed (rotation={rotation}, history={history})")
