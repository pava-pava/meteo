#include <config.h>

#if METEO_ENABLE_DISPLAY
#include "display.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// TFT display libs
#include <Adafruit_GFX.h>       // include Adafruit graphics library
#include <Adafruit_ILI9341.h>   // include Adafruit ILI9341 TFT library
#include "display_fonts.h"
#if METEO_TFT_HISTORY
#include "display_history_captions.h"
#endif
#if defined(ARDUINO_ARCH_AVR)
#include "display_fonts_nano.h"
#endif

namespace {
class MeteoDisplay : public Adafruit_ILI9341 {
 public:
  using Adafruit_ILI9341::Adafruit_ILI9341;
  static constexpr int16_t nativeWidth = 320;
  static constexpr int16_t nativeHeight = 240;

  void setRotation(uint8_t rotation) override {
    Adafruit_ILI9341::setRotation(rotation);
#if !METEO_TFT_BGR
    // Биты поворота MADCTL совпадают с Adafruit_ILI9341, бит BGR сброшен.
    constexpr uint8_t mx = 0x40;
    constexpr uint8_t my = 0x80;
    constexpr uint8_t mv = 0x20;
    constexpr uint8_t orientation[] = {mx, mv, my, mx | my | mv};
    sendCommand(ILI9341_MADCTL, &orientation[rotation % 4], 1);
#endif
    // Keep the address window geometry used by this panel across library installs.
    const bool swapped = rotation & 1;
    _width = swapped ? nativeHeight : nativeWidth;
    _height = swapped ? nativeWidth : nativeHeight;
  }
};

#if METEO_TFT_HARDWARE_SPI
MeteoDisplay tft(METEO_TFT_CS_PIN, METEO_TFT_DC_PIN, METEO_TFT_RST_PIN);
#else
MeteoDisplay tft(METEO_TFT_CS_PIN, METEO_TFT_DC_PIN, METEO_TFT_MOSI_PIN,
                    METEO_TFT_SCK_PIN, METEO_TFT_RST_PIN);
#endif

constexpr uint16_t legacyColor(uint16_t rgb565) {
#if METEO_TFT_BGR
  return rgb565;
#else
  // Сохраняем вид прежней палитры после переключения дисплея с BGR на RGB.
  return ((rgb565 & 0x001F) << 11) | (rgb565 & 0x07E0) | (rgb565 >> 11);
#endif
}

constexpr uint16_t backgroundColor = legacyColor(0x10E4);
constexpr uint16_t labelColor = legacyColor(0xA5D9);
constexpr uint16_t valueColor = legacyColor(0xEFBE);
constexpr uint16_t co2Color = legacyColor(0x7F19);
#if METEO_TFT_CO2_COLOR || METEO_TFT_COLOR_TEST
constexpr uint16_t co2AmberColor = 0xFB01;
constexpr uint16_t co2RedColor = 0xF9E1;
#endif
#if METEO_TFT_CO2_COLOR
constexpr int co2ReturnOffset = METEO_TFT_CO2_HYSTERESIS_PPM > 0 ? METEO_TFT_CO2_HYSTERESIS_PPM : 1;
uint16_t activeCo2Color = labelColor;

uint16_t selectCo2Color(int ppm, bool valid, uint16_t previousColor) {
  if (!valid) {
    return labelColor;
  }
  if (ppm >= METEO_TFT_CO2_RED_PPM ||
      (previousColor == co2RedColor && ppm > METEO_TFT_CO2_RED_PPM - co2ReturnOffset)) {
    return co2RedColor;
  }
  const bool wasAboveAmber = previousColor == co2AmberColor || previousColor == co2RedColor;
  if (ppm >= METEO_TFT_CO2_AMBER_PPM ||
      (wasAboveAmber && ppm > METEO_TFT_CO2_AMBER_PPM - co2ReturnOffset)) {
    return co2AmberColor;
  }
  return co2Color;
}
#endif
constexpr uint16_t dividerColor = legacyColor(0x3229);
constexpr int16_t margin = 12;
constexpr int16_t columnGap = 7;
constexpr int16_t co2UnitWidth = 36;
constexpr int16_t co2UnitGap = 6;
constexpr int16_t co2FieldHeight = 70;
#if METEO_TFT_BUFFERED
constexpr int16_t maxScreenWidth = MeteoDisplay::nativeWidth;
constexpr int16_t canvasWidth = maxScreenWidth - 2 * margin - co2UnitWidth - co2UnitGap;

// Все поля используют один монохромный буфер размером с самое большое поле.
GFXcanvas1 valueCanvas(canvasWidth, co2FieldHeight);
uint16_t valueRow[canvasWidth];
#endif

struct ValueStyle {
  const GFXfont* font;
  uint8_t scale;
};

#if defined(ARDUINO_ARCH_AVR)
constexpr ValueStyle co2Style{&nanoCo2, 2};
constexpr ValueStyle valueStyle{&nanoDigits, 3};
constexpr ValueStyle compactStyle{&nanoDigits, 2};
#else
constexpr ValueStyle co2Style{&interLarge, 1};
constexpr ValueStyle valueStyle{&interMedium, 1};
constexpr ValueStyle compactStyle{&interSmall, 1};
#endif

struct DisplayField {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
  int16_t baseline;
  ValueStyle style;
  ValueStyle compactStyle;
  char previous[16];
};

DisplayField co2Field{};
DisplayField temperatureField{};
DisplayField humidityField{};
DisplayField pressureField{};

#if METEO_TFT_HISTORY
constexpr ValueStyle historyStyle{&interSmall, 1};
constexpr uint16_t increaseColor = METEO_TFT_BGR ? 0x8CFF : 0xFCF1;
constexpr uint16_t decreaseColor = METEO_TFT_BGR ? 0xBF2E : 0x772E;
DisplayField co2DeltaField{};
DisplayField co2AverageField{};
DisplayField temperatureHistoryField{};
DisplayField humidityHistoryField{};
DisplayField pressureHistoryField{};
int8_t co2ArrowDirection = 0;
#endif

void drawCaption(int16_t x, int16_t y, const DisplayCaption& caption) {
  tft.drawBitmap(x, y, caption.pixels, caption.width, caption.height, labelColor);
}

#if METEO_TFT_COLOR_TEST
void showColorTest() {
  constexpr int16_t blockWidth = 24;
  constexpr int16_t blockHeight = 32;
  constexpr int16_t gap = 6;
  // Справа от контрольных цветов идут пары «цвет с картинки / цвет цифр».
  constexpr uint16_t colors[] = {
      ILI9341_RED, ILI9341_GREEN, ILI9341_BLUE, ILI9341_YELLOW,
      0xFE4A, co2AmberColor, 0xFC30, co2RedColor};
  constexpr uint8_t count = sizeof(colors) / sizeof(colors[0]);
  const int16_t left = (tft.width() - count * blockWidth - (count - 1) * gap) / 2;
  const int16_t top = (tft.height() - 2 * blockHeight - gap) / 2;
  tft.fillScreen(ILI9341_BLACK);
  for (uint8_t i = 0; i < count; ++i) {
    const int16_t x = left + i * (blockWidth + gap);
    tft.fillRect(x, top, blockWidth, blockHeight, colors[i]);

    // Нижний ряд передаётся по SPI так же, как буферизованные цифры.
    uint16_t pixels[blockWidth];
    for (auto& pixel : pixels) {
      pixel = colors[i];
    }
    tft.startWrite();
    tft.setAddrWindow(x, top + blockHeight + gap, blockWidth, blockHeight);
    for (int16_t y = 0; y < blockHeight; ++y) {
      tft.writePixels(pixels, blockWidth);
    }
    tft.endWrite();
  }
  delay(4000);
}
#endif

void drawDisplayLayout() {
  // Геометрию рассчитываем по размерам драйвера. Подписи и разделитель рисуем при запуске.
  const int16_t dividerY = tft.height() / 2 + 10;
  const int16_t contentWidth = tft.width() - 2 * margin;
  const int16_t columnWidth = (contentWidth - 2 * columnGap) / 3;
  const int16_t co2Y = dividerY - 84;
  const int16_t labelsY = dividerY + 18;
  const int16_t valuesY = labelsY + 22;
  const int16_t valuesBaseline = valuesY + 26;
  const int16_t co2Baseline = co2Y + 58;
#if defined(ARDUINO_ARCH_ESP8266)
  const bool wide = tft.width() >= MeteoDisplay::nativeWidth;
  const int16_t humidityX = wide ? 116 : margin + columnWidth + columnGap;
  const int16_t pressureX = wide ? 214 : humidityX + columnWidth + columnGap;
  const int16_t temperatureWidth = humidityX - margin - (wide ? 4 : columnGap);
  const int16_t humidityWidth = pressureX - humidityX - (wide ? 5 : columnGap);
  constexpr int16_t pressureRightMargin = 10;
  const int16_t pressureWidth = tft.width() - pressureRightMargin - pressureX;
  const int16_t pressureY = valuesBaseline - 30;
  constexpr int16_t pressureHeight = captionMillimetersStack.height;
#else
  const int16_t unitsY = valuesY + 34;
  const int16_t humidityX = margin + columnWidth + columnGap;
  const int16_t pressureX = humidityX + columnWidth + columnGap;
  const int16_t temperatureWidth = columnWidth;
  const int16_t humidityWidth = columnWidth;
  const int16_t pressureWidth = columnWidth;
  const int16_t pressureY = valuesY;
  constexpr int16_t pressureHeight = 32;
#endif
  const int16_t co2UnitX = tft.width() - margin - co2UnitWidth;
  int16_t co2Width = co2UnitX - margin - co2UnitGap;
  int16_t co2Height = co2FieldHeight;
#if METEO_TFT_HISTORY
  const int16_t deltaX = wide ? tft.width() - 107 : margin;
  const int16_t deltaY = wide ? co2Y + 6 : dividerY - 13;
  const int16_t averageX = wide ? deltaX : deltaX + 80;
  const int16_t averageY = wide ? deltaY + 24 : dividerY - 24;
  const int16_t averageRight = wide ? co2UnitX - co2UnitGap : tft.width() - margin;
  const int16_t historyY = valuesY + 41;
  constexpr int16_t deltaGlyphHeight = 11;
  if (wide) {
    co2Width = deltaX - margin - columnGap;
  } else {
    co2Height = averageY - co2Y;
  }
#endif

  co2Field = {margin, co2Y, co2Width, co2Height, co2Baseline, co2Style, valueStyle, {}};
  temperatureField = {margin, valuesY, temperatureWidth, 32, valuesBaseline,
                      valueStyle, compactStyle, {}};
  humidityField = {humidityX, valuesY, humidityWidth, 32, valuesBaseline,
                   valueStyle, compactStyle, {}};
  pressureField = {pressureX, pressureY, pressureWidth, pressureHeight, valuesBaseline,
                   valueStyle, compactStyle, {}};

  tft.fillScreen(backgroundColor);
  tft.setTextSize(1);
  tft.setTextWrap(false);
#if METEO_TFT_BUFFERED
  valueCanvas.setTextWrap(false);
#endif

  drawCaption(margin, co2Y - 22, captionCo2);
  drawCaption(co2UnitX, co2Baseline - 9, captionPpm);
  tft.drawFastHLine(margin, dividerY, contentWidth, dividerColor);
  drawCaption(margin, labelsY, captionTemperature.width <= temperatureWidth
                                  ? captionTemperature : captionTemperatureCompact);
  drawCaption(humidityX, labelsY, captionHumidity.width <= humidityWidth
                                     ? captionHumidity : captionHumidityCompact);
  drawCaption(pressureX, labelsY, captionPressure);
#if !defined(ARDUINO_ARCH_ESP8266)
  drawCaption(margin, unitsY, captionCelsius);
  drawCaption(humidityX, unitsY, captionPercent);
  drawCaption(pressureX, unitsY, captionMillimeters);
#endif
#if METEO_TFT_HISTORY
  const auto placeHistory = [](DisplayField& field, const DisplayCaption& label,
                               int16_t x, int16_t y, int16_t width) {
    drawCaption(x, y, label);
    const int16_t valueY = y + label.height + 2;
    field = {x, valueY, width, 15, static_cast<int16_t>(valueY + 11),
             historyStyle, historyStyle, {}};
  };
  const int16_t deltaRight = wide ? tft.width() - margin : averageX;
  co2DeltaField = {static_cast<int16_t>(deltaX + 14), deltaY,
                   static_cast<int16_t>(deltaRight - deltaX - 14),
                   deltaGlyphHeight, static_cast<int16_t>(deltaY + deltaGlyphHeight),
                   historyStyle, historyStyle, {}};
  co2ArrowDirection = 0;
  placeHistory(co2AverageField, captionHistoryDay, averageX, averageY, averageRight - averageX);
  placeHistory(temperatureHistoryField, captionHistoryYesterday, margin, historyY, temperatureWidth);
  placeHistory(humidityHistoryField, captionHistoryDay, humidityX, historyY, humidityWidth);
  placeHistory(pressureHistoryField, captionHistoryWeek, pressureX, historyY, pressureWidth);
#endif
}

#if METEO_TFT_BUFFERED
void writeValueField(const DisplayField& field, uint16_t color, int16_t unitX) {
  constexpr int16_t canvasStride = (canvasWidth + 7) / 8;
  const uint8_t* row = valueCanvas.getBuffer();

  tft.startWrite();
  // В одном окне SPI отправляем и фон, и текст. Каждый бит буфера превращаем в пиксель RGB565.
  tft.setAddrWindow(field.x, field.y, field.width, field.height);
  for (int16_t y = 0; y < field.height; ++y, row += canvasStride) {
    for (int16_t x = 0; x < field.width; ++x) {
      const bool foreground = row[x / 8] & (0x80 >> (x % 8));
      valueRow[x] = !foreground ? backgroundColor : (x < unitX ? color : labelColor);
    }
    tft.writePixels(valueRow, field.width);
  }
  tft.endWrite();
}

#endif

#if defined(ARDUINO_ARCH_AVR) && !METEO_TFT_BUFFERED
void writeNanoDigit(const uint8_t* bitmap, const GFXglyph& glyph, int16_t x,
                    int16_t baseline, uint8_t scale, uint16_t color) {
  const uint8_t glyphWidth = pgm_read_byte(&glyph.width);
  const uint8_t glyphHeight = pgm_read_byte(&glyph.height);
  const int16_t top = baseline + static_cast<int8_t>(pgm_read_byte(&glyph.yOffset)) * scale;
  bitmap += pgm_read_word(&glyph.bitmapOffset);
  const uint8_t width = glyphWidth * scale;
  uint16_t row[nanoCo2GlyphWidth * co2Style.scale];
  uint16_t bit = 0;

  tft.startWrite();
  tft.setAddrWindow(x, top, width, glyphHeight * scale);
  for (uint8_t y = 0; y < glyphHeight; ++y) {
    uint8_t pixel = 0;
    for (uint8_t x = 0; x < glyphWidth; ++x, ++bit) {
      const bool foreground = pgm_read_byte(bitmap + bit / 8) & (0x80 >> (bit % 8));
      const uint16_t pixelColor = foreground ? color : backgroundColor;
      for (uint8_t repeat = 0; repeat < scale; ++repeat) {
        row[pixel++] = pixelColor;
      }
    }
    for (uint8_t repeat = 0; repeat < scale; ++repeat) {
      tft.writePixels(row, width);
    }
  }
  tft.endWrite();
}

bool redrawNanoDigits(const DisplayField& field, const char* text, int16_t cursor,
                      ValueStyle style, uint16_t color) {
  const size_t length = strlen(text);
  if (strlen(field.previous) != length) {
    return false;
  }
  const uint8_t first = pgm_read_word(&style.font->first);
  // Цифры имеют одинаковую геометрию. Изменение знака или разделителя сдвигает раскладку.
  for (size_t i = 0; i < length; ++i) {
    const char previous = field.previous[i];
    const char current = text[i];
    if (current < first || current > '9' ||
        (previous != current && (previous < '0' || previous > '9' || current < '0' || current > '9'))) {
      return false;
    }
  }

  const auto* glyphs = static_cast<const GFXglyph*>(pgm_read_ptr(&style.font->glyph));
  const auto* bitmap = static_cast<const uint8_t*>(pgm_read_ptr(&style.font->bitmap));
  for (size_t i = 0; i < length; ++i) {
    const char current = text[i];
    const GFXglyph& glyph = glyphs[current - first];
    if (field.previous[i] != current) {
      writeNanoDigit(bitmap, glyph, cursor, field.baseline, style.scale, color);
    }
    cursor += pgm_read_byte(&glyph.xAdvance) * style.scale;
  }
  return true;
}
#endif

void drawDisplayValue(DisplayField& field, const char* text, uint16_t color,
                      const DisplayCaption* unit = nullptr) {
  if (strcmp(field.previous, text) == 0) {
    return;
  }

  Adafruit_GFX* drawing = &tft;
#if METEO_TFT_BUFFERED
  if (valueCanvas.getBuffer()) {
    drawing = &valueCanvas;
  }
#endif
  int16_t left, top;
  uint16_t width, height;
  ValueStyle style = field.style;
  constexpr int16_t unitGap = 8;
  if (strcmp(text, "--") == 0) {
    unit = nullptr;
  }
  const uint16_t valueWidth = field.width - (unit ? unit->width + unitGap : 0);
  drawing->setFont(style.font);
  drawing->setTextSize(style.scale);
  drawing->getTextBounds(text, 0, 0, &left, &top, &width, &height);
  // Если число не помещается, пробуем компактный шрифт и только потом подставляем прочерк.
  if (width > valueWidth) {
    style = field.compactStyle;
    drawing->setFont(style.font);
    drawing->setTextSize(style.scale);
    drawing->getTextBounds(text, 0, 0, &left, &top, &width, &height);
  }
  if (width == 0 || width > valueWidth) {
    text = "--";
    unit = nullptr;
    drawing->getTextBounds(text, 0, 0, &left, &top, &width, &height);
  }
  if (strcmp(field.previous, text) == 0) {
    return;
  }

#if defined(ARDUINO_ARCH_AVR) && !METEO_TFT_BUFFERED
  if (redrawNanoDigits(field, text, field.x - left, style, color)) {
    strcpy(field.previous, text);
    return;
  }
#endif

  const int16_t unitX = unit ? width + unitGap : field.width;
  const int16_t unitY = unit ? field.baseline - (unit->height == 11 ? 11 : 30) : 0;
  // Число и единицы обновляем одним окном, чтобы убрать следы старого положения.
#if METEO_TFT_BUFFERED
  if (drawing == &valueCanvas) {
    valueCanvas.fillScreen(0);
    valueCanvas.setTextColor(1);
    valueCanvas.setCursor(-left, field.baseline - field.y);
    valueCanvas.print(text);
    if (unit) {
      valueCanvas.drawBitmap(unitX, unitY - field.y, unit->pixels, unit->width, unit->height, 1);
    }
    writeValueField(field, color, unitX);
  } else
#endif
  {
    // На AVR очищаем и перерисовываем только поле, которое изменилось.
    tft.fillRect(field.x, field.y, field.width, field.height, backgroundColor);
    tft.setTextColor(color);
    tft.setCursor(field.x - left, field.baseline);
    tft.print(text);
    if (unit) {
      drawCaption(field.x + unitX, unitY, *unit);
    }
  }
  // Сохраняем показанный текст. Следующий такой же результат не потребует записи по SPI.
  strcpy(field.previous, text);
}

void formatDisplayValue(char (&text)[16], float value, int decimals) {
  // NaN от BME280 превращаем в прочерк, дробные числа выводим с десятичной запятой.
  if (isfinite(value) && fabs(value) < 1000000) {
#if defined(ARDUINO_ARCH_AVR)
    // Обычный snprintf в AVR Libc не форматирует числа с плавающей точкой.
    dtostrf(value, 0, decimals, text);
    const size_t length = strlen(text);
#else
    const int length = snprintf(text, sizeof(text), "%.*f", decimals, value);
#endif
    if (length > 0 && length < static_cast<int>(sizeof(text))) {
      if (char* decimalPoint = strchr(text, '.')) {
        *decimalPoint = ',';
      }
      return;
    }
  }
  strcpy(text, "--");
}
}  // namespace

void initDisplay() {
  tft.begin();
  tft.setRotation(METEO_TFT_ROTATION);
#if METEO_TFT_COLOR_TEST
  showColorTest();
#endif
  drawDisplayLayout();
}

void updateDisplay(int co2, bool co2Valid, float temperature, float humidity,
                   float pressureMmHg) {
  char text[16];
#if defined(ARDUINO_ARCH_AVR)
  itoa(co2, text, 10);
#else
  snprintf(text, sizeof(text), "%d", co2);
#endif
#if METEO_TFT_CO2_COLOR
  const uint16_t color = selectCo2Color(co2, co2Valid, activeCo2Color);
  if (color != activeCo2Color) {
    // При смене цвета перерисовываем даже те цифры, которые не изменились.
    co2Field.previous[0] = '\0';
    activeCo2Color = color;
  }
#else
  const uint16_t color = co2Color;
#endif
  drawDisplayValue(co2Field, co2Valid ? text : "--", color);

#if defined(ARDUINO_ARCH_ESP8266)
  const auto* temperatureUnit = &captionCelsius;
  const auto* humidityUnit = &captionPercent;
  const auto* pressureUnit = &captionMillimetersStack;
#else
  constexpr const DisplayCaption* temperatureUnit = nullptr;
  constexpr const DisplayCaption* humidityUnit = nullptr;
  constexpr const DisplayCaption* pressureUnit = nullptr;
#endif
  formatDisplayValue(text, temperature, 1);
  drawDisplayValue(temperatureField, text, valueColor, temperatureUnit);
  formatDisplayValue(text, humidity, 0);
  drawDisplayValue(humidityField, text, valueColor, humidityUnit);
  formatDisplayValue(text, pressureMmHg, 0);
  drawDisplayValue(pressureField, text, valueColor, pressureUnit);
}
#if METEO_TFT_HISTORY
void updateDisplayHistory(int co2, bool co2Valid, const DisplayComparison& comparison) {
  char text[16];
  int8_t direction = 0;
  if (co2Valid && isfinite(comparison.co2Day)) {
    const long delta = co2 - lroundf(comparison.co2Day);
    snprintf(text, sizeof(text), delta == 0 ? "%ld" : "%+ld", delta);
    direction = (delta > 0) - (delta < 0);
  } else {
    strcpy(text, "--");
  }
  drawDisplayValue(co2DeltaField, text, valueColor);
  if (direction != co2ArrowDirection) {
    const int16_t x = co2DeltaField.x - 10;
    const int16_t y = co2DeltaField.y + co2DeltaField.height / 2;
    tft.fillRect(x - 3, y - 4, 7, 9, backgroundColor);
    if (direction != 0) {
      const uint16_t color = direction > 0 ? increaseColor : decreaseColor;
      const int16_t tip = y - direction * 4;
      const int16_t wing = y - direction;
      tft.drawFastVLine(x, y - 4, 9, color);
      tft.drawLine(x - 3, wing, x, tip, color);
      tft.drawLine(x + 3, wing, x, tip, color);
    }
    co2ArrowDirection = direction;
  }

  formatDisplayValue(text, comparison.co2Day, 0);
  drawDisplayValue(co2AverageField, text, labelColor);
  formatDisplayValue(text, comparison.temperatureYesterday, 1);
  drawDisplayValue(temperatureHistoryField, text, labelColor);
  formatDisplayValue(text, comparison.humidityDay, 0);
  drawDisplayValue(humidityHistoryField, text, labelColor);
  formatDisplayValue(text, comparison.pressureWeek, 0);
  drawDisplayValue(pressureHistoryField, text, labelColor);
}
#endif
#endif  // METEO_ENABLE_DISPLAY
