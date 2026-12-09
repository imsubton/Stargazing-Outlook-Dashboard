#include "ui_screens.h"

#include <SPI.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <XPT2046_Touchscreen.h>
#include <math.h>
#include <stdio.h>
#include <time.h>

#include "astro_math.h"

namespace {
constexpr uint16_t kWidth = 320;
constexpr uint16_t kHeight = 240;
constexpr uint16_t kHeaderHeight = 26;
constexpr uint16_t kNavTop = 212;
constexpr uint16_t kTouchDebounceMs = 220;
constexpr uint8_t kEventItemsPerPage = 4;

constexpr uint8_t kTouchClkPin = 25;
constexpr uint8_t kTouchMisoPin = 39;
constexpr uint8_t kTouchMosiPin = 32;
constexpr uint8_t kTouchCsPin = 33;
constexpr uint8_t kTouchIrqPin = 36;
constexpr int16_t kTouchRawXMin = 200;
constexpr int16_t kTouchRawXMax = 3700;
constexpr int16_t kTouchRawYMin = 240;
constexpr int16_t kTouchRawYMax = 3800;

enum class ColorRole : uint8_t {
  Bg,
  CardBg,
  CardBorder,
  PillBg,
  Text,
  Muted,
  Gold,
  Cyan,
  Green,
  GreenBg,
  Amber,
  AmberBg,
  Coral,
  CoralBg,
  MoonDark,
  BarHeavy
};

struct ThemePalette {
  uint16_t bg;
  uint16_t cardBg;
  uint16_t cardBorder;
  uint16_t pillBg;
  uint16_t text;
  uint16_t muted;
  uint16_t gold;
  uint16_t cyan;
  uint16_t green;
  uint16_t greenBg;
  uint16_t amber;
  uint16_t amberBg;
  uint16_t coral;
  uint16_t coralBg;
  uint16_t moonDark;
  uint16_t barHeavy;
};

constexpr ThemePalette kThemes[kThemeCount] = {
    // 0: Deep Space (navy cards, cyan/white text)
    {0x0022, 0x08A4, 0x2188, 0x1947, 0xF7BE, 0x8C71, 0xFE60, 0x3E7F,
     0x1E6B, 0x0A24, 0xFD20, 0x3940, 0xF248, 0x3882, 0x18E5, 0x4354},
    // 1: Astro Amber (charcoal cards, warm gold/amber text)
    {0x0841, 0x18C3, 0x41A4, 0x2944, 0xFF56, 0x9C50, 0xFD60, 0xFBE4,
     0x6E48, 0x1A02, 0xFC80, 0x3920, 0xE226, 0x3861, 0x2103, 0x5248},
    // 2: Emerald Scope (dark slate cards, mint/green text)
    {0x00A1, 0x0963, 0x1A66, 0x1245, 0xDFBC, 0x6C90, 0x5FEA, 0x3F77,
     0x2F4E, 0x0A43, 0xDEA6, 0x3201, 0xE2C8, 0x38A2, 0x11A4, 0x3369},
    // 3: Night Vision Red (black/dark-crimson cards, pure red text)
    {0x0000, 0x1800, 0x4800, 0x3000, 0xC800, 0x6800, 0xE800, 0xE000,
     0x9800, 0x2800, 0xA800, 0x2000, 0x8800, 0x2000, 0x2000, 0x4000},
};

const char *themeShortLabel(uint8_t themeId) {
  switch (themeId) {
    case 1: return "Amber";
    case 2: return "Mint";
    case 3: return "Red";
    default: return "Space";
  }
}

uint8_t activeThemeId(const AppState &state) {
  if (state.nightVision) return 3;
  return state.settings.themeId < kThemeCount ? state.settings.themeId : 0;
}

uint16_t themeColor(const AppState &state, ColorRole role) {
  const ThemePalette &p = kThemes[activeThemeId(state)];
  switch (role) {
    case ColorRole::Bg:         return p.bg;
    case ColorRole::CardBg:     return p.cardBg;
    case ColorRole::CardBorder: return p.cardBorder;
    case ColorRole::PillBg:     return p.pillBg;
    case ColorRole::Text:       return p.text;
    case ColorRole::Muted:      return p.muted;
    case ColorRole::Gold:       return p.gold;
    case ColorRole::Cyan:       return p.cyan;
    case ColorRole::Green:      return p.green;
    case ColorRole::GreenBg:    return p.greenBg;
    case ColorRole::Amber:      return p.amber;
    case ColorRole::AmberBg:    return p.amberBg;
    case ColorRole::Coral:      return p.coral;
    case ColorRole::CoralBg:    return p.coralBg;
    case ColorRole::MoonDark:   return p.moonDark;
    case ColorRole::BarHeavy:   return p.barHeavy;
  }
  return p.bg;
}

TFT_eSPI display;
SPIClass touchSpi(HSPI);
XPT2046_Touchscreen touch(kTouchCsPin, kTouchIrqPin);
uint32_t lastTouchMs = 0;

// Keep larger scratch arrays off the loopTask stack
UpcomingEvent eventRowsScratch[kMaxUpcomingEvents];
int16_t chartCenterXScratch[kMaxNightHours];
int16_t chartSunYScratch[kMaxNightHours];
int16_t chartMoonYScratch[kMaxNightHours];
const AppState kSetupScreenState{};

float toDisplayTemp(const AppState &state, float tempC) {
  return state.settings.useFahrenheit ? (tempC * 9.0f / 5.0f + 32.0f) : tempC;
}

float toDisplayTempDelta(const AppState &state, float deltaC) {
  return state.settings.useFahrenheit ? (deltaC * 9.0f / 5.0f) : deltaC;
}

float toDisplayWind(const AppState &state, float windKmh) {
  return state.settings.useFahrenheit ? (windKmh * 0.621371f) : windKmh;
}

const char *tempUnitChar(const AppState &state) {
  return state.settings.useFahrenheit ? "F" : "C";
}

const char *windUnitStr(const AppState &state) {
  return state.settings.useFahrenheit ? "mph" : "km/h";
}

void drawSmallText(const AppState &state, const char *value, int16_t x, int16_t y,
                   ColorRole role = ColorRole::Text, uint8_t datum = TL_DATUM,
                   uint8_t size = 1) {
  display.setFreeFont(nullptr);
  display.setTextFont(1);
  display.setTextSize(size);
  display.setTextDatum(datum);
  display.setTextColor(themeColor(state, role));
  display.drawString(value, x, y);
}

void drawFreeText(const AppState &state, const GFXfont *font, const char *value,
                  int16_t x, int16_t y, ColorRole role = ColorRole::Text,
                  uint8_t datum = TL_DATUM) {
  display.setFreeFont(font);
  display.setTextSize(1);
  display.setTextDatum(datum);
  display.setTextColor(themeColor(state, role));
  display.drawString(value, x, y);
}

void drawCard(const AppState &state, int16_t x, int16_t y, int16_t w, int16_t h,
              int16_t radius = 7, ColorRole borderRole = ColorRole::CardBorder) {
  display.fillRoundRect(x, y, w, h, radius, themeColor(state, ColorRole::CardBg));
  display.drawRoundRect(x, y, w, h, radius, themeColor(state, borderRole));
}

void drawPill(const AppState &state, int16_t x, int16_t y, int16_t w, int16_t h,
              int16_t radius, ColorRole fillRole, ColorRole borderRole,
              const char *label, ColorRole textRole) {
  display.fillRoundRect(x, y, w, h, radius, themeColor(state, fillRole));
  display.drawRoundRect(x, y, w, h, radius, themeColor(state, borderRole));
  drawSmallText(state, label, x + w / 2, y + h / 2, textRole, MC_DATUM, 1);
}

void drawHeaderClock(const AppState &state) {
  char clockText[16];
  astroFormatClock(time(nullptr), state.settings.use24Hour, clockText, sizeof(clockText));
  display.setFreeFont(nullptr);
  display.setTextFont(1);
  display.setTextSize(1);
  display.setTextDatum(TR_DATUM);
  display.setTextPadding(60);
  display.setTextColor(themeColor(state, ColorRole::Muted),
                       themeColor(state, ColorRole::Bg));
  display.drawString(clockText, 312, 4);
  display.setTextPadding(0);
}

void header(const AppState &state, const char *title) {
  display.fillRect(0, 0, kWidth, kHeaderHeight, themeColor(state, ColorRole::Bg));
  drawFreeText(state, &FreeSansBold9pt7b, title, 10, 14, ColorRole::Text, ML_DATUM);
  drawHeaderClock(state);
  if (activeThemeId(state) == 3) {
    drawSmallText(state, "NIGHT", 312, 15, ColorRole::Gold, TR_DATUM);
  }
}

void nav(const AppState &state) {
  display.fillRect(0, kNavTop, kWidth, kHeight - kNavTop,
                   themeColor(state, ColorRole::CardBg));
  display.drawFastHLine(0, kNavTop, kWidth, themeColor(state, ColorRole::CardBorder));
  const char *labels[] = {"Outlook", "Targets", "Events", "Settings"};
  for (uint8_t i = 0; i < 4; ++i) {
    const bool active = (static_cast<uint8_t>(state.screen) == i);
    const int16_t bx = i * 80 + 5;
    if (active) {
      display.fillRoundRect(bx, kNavTop + 4, 70, 21, 6,
                            themeColor(state, ColorRole::PillBg));
      display.drawRoundRect(bx, kNavTop + 4, 70, 21, 6,
                            themeColor(state, ColorRole::Gold));
    }
    drawSmallText(state, labels[i], i * 80 + 40, kNavTop + 14,
                  active ? ColorRole::Gold : ColorRole::Muted, MC_DATUM);
  }
}

void drawWeatherIcon(const AppState &state, int16_t cx, int16_t cy, uint8_t cloudPct) {
  const uint16_t cardBg = themeColor(state, ColorRole::CardBg);
  const uint16_t gold = themeColor(state, ColorRole::Gold);
  const uint16_t cloudMain = themeColor(state, ColorRole::Text);
  const uint16_t cloudBack = themeColor(state, ColorRole::Muted);

  if (cloudPct <= 25) {
    display.fillCircle(cx - 2, cy, 8, gold);
    display.fillCircle(cx + 3, cy - 2, 7, cardBg);
    display.drawFastHLine(cx + 6, cy - 7, 5, gold);
    display.drawFastVLine(cx + 8, cy - 9, 5, gold);
    display.drawFastHLine(cx + 5, cy + 5, 3, cloudMain);
    display.drawFastVLine(cx + 6, cy + 4, 3, cloudMain);
  } else if (cloudPct <= 65) {
    display.fillCircle(cx + 5, cy - 6, 5, gold);
    display.fillCircle(cx + 8, cy - 8, 4, cardBg);
    display.fillCircle(cx - 5, cy + 2, 5, cloudMain);
    display.fillCircle(cx + 1, cy - 1, 6, cloudMain);
    display.fillCircle(cx + 7, cy + 3, 4, cloudMain);
    display.fillRoundRect(cx - 10, cy + 1, 21, 7, 3, cloudMain);
  } else {
    display.fillCircle(cx + 4, cy - 4, 5, cloudBack);
    display.fillCircle(cx + 9, cy - 1, 4, cloudBack);
    display.fillCircle(cx - 6, cy + 2, 5, cloudMain);
    display.fillCircle(cx, cy - 1, 6, cloudMain);
    display.fillCircle(cx + 6, cy + 3, 4, cloudMain);
    display.fillRoundRect(cx - 11, cy + 1, 21, 7, 3, cloudMain);
  }
}

void drawMoonGraphic(const AppState &state, int16_t cx, int16_t cy, int16_t radius,
                     double phase, float illumPercent) {
  // New Moon (< 3%): dark interior matching card background + crisp 1px muted outline
  if (illumPercent < 3.0f) {
    display.fillCircle(cx, cy, radius, themeColor(state, ColorRole::CardBg));
    display.drawCircle(cx, cy, radius, themeColor(state, ColorRole::Muted));
    return;
  }

  const uint16_t darkFill = themeColor(state, ColorRole::MoonDark);
  const uint16_t litFill = themeColor(state, ColorRole::Gold);
  const uint16_t rimColor = themeColor(state, ColorRole::CardBorder);

  display.fillCircle(cx, cy, radius, darkFill);
  const double cosPhase = cos(phase * 2.0 * PI);
  for (int16_t dy = -radius; dy <= radius; ++dy) {
    const double halfW = sqrt(static_cast<double>(radius * radius - dy * dy));
    const double xTerm = cosPhase * halfW;
    int16_t x1 = 0;
    int16_t x2 = -1;
    if (phase < 0.5) {
      x1 = static_cast<int16_t>(ceil(xTerm));
      x2 = static_cast<int16_t>(floor(halfW));
    } else {
      x1 = static_cast<int16_t>(ceil(-halfW));
      x2 = static_cast<int16_t>(floor(xTerm));
    }
    if (x2 >= x1) {
      display.drawFastHLine(cx + x1, cy + dy, x2 - x1 + 1, litFill);
    }
  }
  display.drawCircle(cx, cy, radius, rimColor);
}

void drawSeeingBadge(const AppState &state, uint8_t cloudPct, float minDewSpreadC) {
  const char *label = "OVERCAST";
  ColorRole fill = ColorRole::CoralBg;
  ColorRole fg = ColorRole::Coral;

  if (cloudPct <= 25 && (!isfinite(minDewSpreadC) || minDewSpreadC >= kDewRiskThresholdC)) {
    label = "CLEAR";
    fill = ColorRole::GreenBg;
    fg = ColorRole::Green;
  } else if (cloudPct <= 65) {
    label = "PARTIAL";
    fill = ColorRole::AmberBg;
    fg = ColorRole::Amber;
  }
  drawPill(state, 200, 28, 80, 18, 9, fill, fg, label, fg);
}

void renderTonight(const AppState &state) {
  header(state, "Stargazing Outlook");
  if (!state.weather.valid || state.weather.nightCount == 0) {
    drawCard(state, 12, 46, 296, 134, 8);
    if (WiFi.status() != WL_CONNECTED) {
      drawFreeText(state, &FreeSansBold9pt7b, "Wi-Fi Not Connected", 160, 84,
                   ColorRole::Gold, MC_DATUM);
      drawSmallText(state, "Open Settings -> Change Wi-Fi", 160, 114,
                    ColorRole::Text, MC_DATUM);
      drawSmallText(state, "or hold BOOT button for 3 seconds", 160, 132,
                    ColorRole::Muted, MC_DATUM);
    } else if (!state.locationConfigured) {
      drawFreeText(state, &FreeSansBold9pt7b, "Set Location in Browser", 160, 78,
                   ColorRole::Text, MC_DATUM);
      drawFreeText(state, &FreeSansBold9pt7b, "http://stargazer.local", 160, 112,
                   ColorRole::Gold, MC_DATUM);
      char ipLine[48];
      snprintf(ipLine, sizeof(ipLine), "or http://%s", WiFi.localIP().toString().c_str());
      drawSmallText(state, ipLine, 160, 142, ColorRole::Cyan, MC_DATUM);
    } else {
      drawFreeText(state, &FreeSansBold9pt7b, "Loading Forecast...", 160, 96,
                   ColorRole::Cyan, MC_DATUM);
      drawSmallText(state, "Tap Settings -> Refresh Now to retry", 160, 128,
                    ColorRole::Muted, MC_DATUM);
    }
    nav(state);
    return;
  }

  const uint8_t baseIdx = astroActiveNightIndex(state.weather, time(nullptr));
  const uint8_t availableDays =
      (state.weather.nightCount > baseIdx) ? (state.weather.nightCount - baseIdx) : 1;
  const uint8_t relIdx = min(state.selectedDayIndex, static_cast<uint8_t>(availableDays - 1));
  const uint8_t dayIdx = baseIdx + relIdx;
  const NightForecast &night = state.weather.nights[dayIdx];
  const bool isTonight = (relIdx == 0);

  // Sub-header: 7-day scroller (< Date > + Sky Rating pill)
  drawPill(state, 8, 28, 28, 18, 5, ColorRole::CardBg, ColorRole::CardBorder,
           "<", relIdx > 0 ? ColorRole::Gold : ColorRole::Muted);

  char dateLabel[32];
  char shortDate[16];
  astroFormatLocalTime(night.sunset, shortDate, sizeof(shortDate), "%a %b %d");
  if (isTonight) {
    snprintf(dateLabel, sizeof(dateLabel), "Tonight  %s", shortDate);
  } else {
    snprintf(dateLabel, sizeof(dateLabel), "%s  [Now]", shortDate);
  }
  drawPill(state, 40, 28, 156, 18, 5, ColorRole::CardBg,
           isTonight ? ColorRole::CardBorder : ColorRole::Cyan,
           dateLabel, isTonight ? ColorRole::Text : ColorRole::Cyan);

  drawSeeingBadge(state, night.avgCloudPercent, night.minDewSpreadC);

  const bool hasNextDay = (relIdx + 1 < availableDays);
  drawPill(state, 284, 28, 28, 18, 5, ColorRole::CardBg, ColorRole::CardBorder,
           ">", hasNextDay ? ColorRole::Gold : ColorRole::Muted);

  // Top-left card: Weather, Dew Risk, Sunset/Sunrise & True Dark (-18 deg)
  drawCard(state, 8, 49, 188, 66, 7);
  drawWeatherIcon(state, 24, 67, night.avgCloudPercent);

  const float heroTempC =
      (isTonight && isfinite(state.weather.currentTemperatureC))
          ? state.weather.currentTemperatureC
          : night.lowTempC;
  char line[64];
  if (isfinite(heroTempC)) {
    snprintf(line, sizeof(line), "%.0f", toDisplayTemp(state, heroTempC));
    drawFreeText(state, &FreeSansBold12pt7b, line, 41, 68, ColorRole::Text, ML_DATUM);
    const int16_t numW = display.textWidth(line);
    const int16_t degX = 41 + numW + 5;
    display.drawCircle(degX, 60, 2, themeColor(state, ColorRole::Muted));
    drawFreeText(state, &FreeSans9pt7b, tempUnitChar(state), degX + 5, 67,
                 ColorRole::Muted, ML_DATUM);
  }

  const bool dewRisk = isfinite(night.minDewSpreadC) && (night.minDewSpreadC < kDewRiskThresholdC);
  if (isTonight && isfinite(night.lowTempC)) {
    snprintf(line, sizeof(line), "Low %.0f%s", toDisplayTemp(state, night.lowTempC),
             tempUnitChar(state));
    drawSmallText(state, line, 190, 53, ColorRole::Cyan, TR_DATUM);
  } else {
    drawSmallText(state, "Night Low", 190, 53, ColorRole::Cyan, TR_DATUM);
  }

  if (dewRisk) {
    drawPill(state, 130, 64, 60, 13, 4, ColorRole::CoralBg, ColorRole::Coral,
             "DEW RISK", ColorRole::Coral);
    snprintf(line, sizeof(line), "Dew +%.1f%s", toDisplayTempDelta(state, night.minDewSpreadC),
             tempUnitChar(state));
    drawSmallText(state, line, 190, 78, ColorRole::Amber, TR_DATUM);
  } else {
    if (isfinite(night.minDewSpreadC)) {
      snprintf(line, sizeof(line), "Dew +%.0f%s", toDisplayTempDelta(state, night.minDewSpreadC),
               tempUnitChar(state));
      drawSmallText(state, line, 190, 65, ColorRole::Muted, TR_DATUM);
    }
    if (isTonight && isfinite(state.weather.currentHumidityPercent)) {
      snprintf(line, sizeof(line), "Hum %.0f%%", state.weather.currentHumidityPercent);
      drawSmallText(state, line, 190, 76, ColorRole::Muted, TR_DATUM);
    } else if (isfinite(night.avgTempC)) {
      snprintf(line, sizeof(line), "Avg %.0f%s", toDisplayTemp(state, night.avgTempC),
               tempUnitChar(state));
      drawSmallText(state, line, 190, 76, ColorRole::Muted, TR_DATUM);
    }
  }

  char setStr[12], riseStr[12];
  astroFormatShortTime(night.sunset, state.settings.use24Hour, setStr, sizeof(setStr));
  astroFormatShortTime(night.sunrise, state.settings.use24Hour, riseStr, sizeof(riseStr));
  snprintf(line, sizeof(line), "Sun %s-%s", setStr, riseStr);
  drawSmallText(state, line, 14, 88, ColorRole::Text);
  snprintf(line, sizeof(line), "%.0f%s",
           isfinite(night.avgWindKmh) ? toDisplayWind(state, night.avgWindKmh) : 0.0f,
           state.settings.useFahrenheit ? "mph" : "kmh");
  drawSmallText(state, line, 190, 88, ColorRole::Muted, TR_DATUM);

  if (night.astroDusk > 0 && night.astroDawn > night.astroDusk) {
    char duskStr[12], dawnStr[12];
    astroFormatShortTime(night.astroDusk, state.settings.use24Hour, duskStr, sizeof(duskStr));
    astroFormatShortTime(night.astroDawn, state.settings.use24Hour, dawnStr, sizeof(dawnStr));
    snprintf(line, sizeof(line), "Dark %s-%s", duskStr, dawnStr);
    drawSmallText(state, line, 14, 101, ColorRole::Cyan);
  } else {
    drawSmallText(state, "No True Dark (-18)", 14, 101, ColorRole::Amber);
  }
  snprintf(line, sizeof(line), "C%u%%", night.avgCloudPercent);
  drawSmallText(state, line, 190, 101, ColorRole::Muted, TR_DATUM);

  // Top-right card: Lunar phase, Moonrise & Moonset
  drawCard(state, 200, 49, 112, 66, 7);
  const time_t moonTs = night.midpointUtc > 0 ? night.midpointUtc : time(nullptr);
  const double phase = astroMoonPhase(moonTs);
  const float illum = astroMoonIllumination(moonTs);
  drawMoonGraphic(state, 222, 71, 15, phase, illum);

  snprintf(line, sizeof(line), "%.0f%%", illum);
  drawSmallText(state, line, 243, 54, illum < 3.0f ? ColorRole::Muted : ColorRole::Gold);

  char mrStr[12], msStr[12];
  astroFormatShortTime(night.moonrise, state.settings.use24Hour, mrStr, sizeof(mrStr));
  astroFormatShortTime(night.moonset, state.settings.use24Hour, msStr, sizeof(msStr));
  snprintf(line, sizeof(line), "R %s", mrStr);
  drawSmallText(state, line, 243, 67, ColorRole::Cyan);
  snprintf(line, sizeof(line), "S %s", msStr);
  drawSmallText(state, line, 243, 80, ColorRole::Muted);

  drawSmallText(state, astroMoonPhaseName(phase), 256, 102,
                illum < 3.0f ? ColorRole::Muted : ColorRole::Gold, MC_DATUM);

  // Single-line Prime Target Tonight callout strip
  display.fillRoundRect(8, 118, 304, 15, 4, themeColor(state, ColorRole::PillBg));
  display.drawRoundRect(8, 118, 304, 15, 4, themeColor(state, ColorRole::CardBorder));
  if (night.primeTargetIndex >= 0 && night.primeTargetIndex < kTargetCount) {
    const CelestialTarget &pt = astroTarget(static_cast<uint8_t>(night.primeTargetIndex));
    const bool isFav = (state.favoriteMask & (1ULL << night.primeTargetIndex)) != 0;
    char pkStr[12];
    astroFormatShortTime(night.primeTargetPeakTime, state.settings.use24Hour,
                         pkStr, sizeof(pkStr));
    snprintf(line, sizeof(line), "%sPrime: %s (%d deg @ %s)",
             isFav ? "* " : "", pt.name, static_cast<int>(night.primeTargetAltDeg), pkStr);
    drawSmallText(state, line, 14, 125, ColorRole::Gold, ML_DATUM);
  } else {
    drawSmallText(state, "Prime: No targets above 15 deg", 14, 125, ColorRole::Muted, ML_DATUM);
  }

  // Bottom card: Dynamic consecutive dark-hour cloud bars + Sun & Moon altitude curves
  drawCard(state, 8, 136, 304, 73, 7);

  // Compact legend (left) + selected hour readout (right)
  drawSmallText(state, "Cld", 14, 140, ColorRole::Muted);
  display.fillRect(36, 143, 7, 2, themeColor(state, ColorRole::Amber));
  drawSmallText(state, "Sun", 45, 140, ColorRole::Amber);
  display.fillRect(67, 143, 7, 2, themeColor(state, ColorRole::Cyan));
  drawSmallText(state, "Mn", 76, 140, ColorRole::Cyan);

  const uint8_t nBins = night.binCount;
  const uint8_t selectedBin =
      nBins > 0 ? min(state.selectedWeatherBar, static_cast<uint8_t>(nBins - 1)) : 0;
  if (nBins > 0) {
    char binHr[12];
    astroFormatShortTime(night.binTime[selectedBin], state.settings.use24Hour,
                         binHr, sizeof(binHr));
    snprintf(line, sizeof(line), "%s %u%% %.0f%s %.0f%s",
             binHr, night.binCloudPercent[selectedBin],
             isfinite(night.binTempC[selectedBin])
                 ? toDisplayTemp(state, night.binTempC[selectedBin])
                 : 0.0f,
             tempUnitChar(state),
             isfinite(night.binWindKmh[selectedBin])
                 ? toDisplayWind(state, night.binWindKmh[selectedBin])
                 : 0.0f,
             windUnitStr(state));
    drawSmallText(state, line, 305, 140, ColorRole::Gold, TR_DATUM);
  }

  const int16_t chartX = 16;
  const int16_t chartW = 288;
  const int16_t chartY = 151;
  const int16_t chartH = 42;
  display.drawFastHLine(chartX, chartY + chartH, chartW,
                        themeColor(state, ColorRole::CardBorder));

  auto altToY = [&](int8_t deg) -> int16_t {
    const int16_t clamped = max(static_cast<int16_t>(-60),
                                min(static_cast<int16_t>(80), static_cast<int16_t>(deg)));
    return static_cast<int16_t>(chartY + chartH - 1 - ((clamped + 60) * (chartH - 2)) / 140);
  };

  if (nBins > 0) {
    // 1. Draw consecutive hourly cloud cover bars
    for (uint8_t i = 0; i < nBins && i < kMaxNightHours; ++i) {
      const int16_t x0 = chartX + (i * chartW) / nBins;
      const int16_t x1 = chartX + ((i + 1) * chartW) / nBins;
      const int16_t barW = max(static_cast<int16_t>(4), static_cast<int16_t>((x1 - x0) - 2));
      const int16_t bx = x0 + 1;
      chartCenterXScratch[i] = bx + barW / 2;
      chartSunYScratch[i] = altToY(night.binSunAltDeg[i]);
      chartMoonYScratch[i] = altToY(night.binMoonAltDeg[i]);

      const uint8_t cloudPct = night.binCloudPercent[i];
      const int16_t barH =
          max(static_cast<int16_t>(2),
              static_cast<int16_t>(cloudPct * (chartH - 3) / 100));
      ColorRole barRole = ColorRole::Green;
      if (cloudPct > 65) {
        barRole = ColorRole::BarHeavy;
      } else if (cloudPct > 25) {
        barRole = ColorRole::AmberBg;
      }
      display.fillRoundRect(bx, chartY + chartH - barH, barW, barH, 2,
                            themeColor(state, barRole));
      if (i == selectedBin) {
        display.drawRect(bx - 1, chartY, barW + 2, chartH,
                         themeColor(state, ColorRole::Gold));
      }
    }

    // 2. Draw dashed 0-degree horizon reference line
    const int16_t horizonY = altToY(0);
    const uint16_t horizonCol = themeColor(state, ColorRole::Muted);
    for (int16_t dx = chartX; dx < chartX + chartW; dx += 5) {
      display.drawFastHLine(dx, horizonY, 2, horizonCol);
    }

    // 3. Overlay smooth Sun altitude curve (amber/orange) and Moon altitude curve (silver/cyan)
    const uint16_t sunCol = themeColor(state, ColorRole::Amber);
    const uint16_t moonCol = themeColor(state, ColorRole::Cyan);
    for (uint8_t i = 0; i + 1 < nBins && i + 1 < kMaxNightHours; ++i) {
      display.drawLine(chartCenterXScratch[i], chartSunYScratch[i],
                       chartCenterXScratch[i + 1], chartSunYScratch[i + 1], sunCol);
      display.drawLine(chartCenterXScratch[i], chartSunYScratch[i] + 1,
                       chartCenterXScratch[i + 1], chartSunYScratch[i + 1] + 1, sunCol);
      display.drawLine(chartCenterXScratch[i], chartMoonYScratch[i],
                       chartCenterXScratch[i + 1], chartMoonYScratch[i + 1], moonCol);
      display.drawLine(chartCenterXScratch[i], chartMoonYScratch[i] - 1,
                       chartCenterXScratch[i + 1], chartMoonYScratch[i + 1] - 1, moonCol);
    }
    for (uint8_t i = 0; i < nBins && i < kMaxNightHours; ++i) {
      if (night.binMoonAltDeg[i] >= 0) {
        display.fillCircle(chartCenterXScratch[i], chartMoonYScratch[i], 2, moonCol);
      }
    }

    // 4. Compact X-axis labels (6p, 9p, 12a, 3a in 12h; 18, 21, 00, 03 in 24h)
    const uint8_t stride = (nBins > 10) ? 3 : ((nBins > 6) ? 2 : 1);
    for (uint8_t i = 0; i < nBins && i < kMaxNightHours; ++i) {
      if (i % stride != 0) continue;
      char hrLbl[8];
      astroFormatHourAxis(night.binTime[i], state.settings.use24Hour, hrLbl, sizeof(hrLbl));
      drawSmallText(state, hrLbl, chartCenterXScratch[i], chartY + chartH + 4,
                    i == selectedBin ? ColorRole::Gold : ColorRole::Muted, TC_DATUM);
    }
  }

  nav(state);
}

void renderTargets(const AppState &state) {
  header(state, "Targets & Favorites");
  const time_t now = time(nullptr);
  uint8_t visible[kTargetCount];
  const uint8_t visibleCount = astroBuildVisibleTargets(state, now, visible, kTargetCount);

  uint8_t activeIdx = state.targetIndex < kTargetCount ? state.targetIndex : 0;
  uint8_t displayPos = 0;
  bool foundInVisible = false;
  for (uint8_t i = 0; i < visibleCount; ++i) {
    if (visible[i] == activeIdx) {
      displayPos = i;
      foundInVisible = true;
      break;
    }
  }
  if (!foundInVisible && visibleCount > 0) {
    activeIdx = visible[0];
    displayPos = 0;
  }

  const CelestialTarget &target = astroTarget(activeIdx);
  float raHours = 0.0f, decDegrees = 0.0f;
  astroTargetCoordinates(activeIdx, now, raHours, decDegrees);
  const float altitude = astroAltitudeDegrees(now, state.settings.latitude,
                                              state.settings.longitude, raHours, decDegrees);
  const float maxAltTonight = astroMaxAltitudeTonight(
      state.weather, now, state.settings.latitude, state.settings.longitude, raHours, decDegrees);
  const time_t sunset = astroTonightSunset(state.weather, now);
  const time_t sunrise = astroTonightSunrise(state.weather, now);
  const time_t transitStart = (sunset > 0 && now < sunset) ? sunset : now;
  const time_t transit = astroNextTransit(transitStart, state.settings.longitude, raHours);
  const bool transitsTonight =
      sunset > 0 && sunrise > sunset && transit >= sunset && transit <= sunrise;
  const float moonIllum = astroMoonIllumination(now);
  const TargetSuitability suit =
      astroTargetSuitability(target, state.settings.bortleClass, moonIllum);
  const bool isDimmed = (suit == TargetSuitability::Dimmed);
  const bool isHighlight = (suit == TargetSuitability::Highlight);

  drawCard(state, 8, 32, 304, 136, 8,
           isHighlight ? ColorRole::Green : ColorRole::CardBorder);
  drawFreeText(state, &FreeSansBold12pt7b, target.name, 18, 53,
               isDimmed ? ColorRole::Muted : ColorRole::Text, ML_DATUM);

  // Badge row: Catalog + Filter/Gear category + Suitability/Bortle
  drawPill(state, 16, 68, 88, 18, 5, ColorRole::PillBg, ColorRole::CardBorder,
           target.catalog, isDimmed ? ColorRole::Muted : ColorRole::Cyan);

  ColorRole catFill = ColorRole::PillBg;
  ColorRole catFg = ColorRole::Text;
  if (isDimmed) {
    catFill = ColorRole::AmberBg;
    catFg = ColorRole::Amber;
  } else if (isHighlight) {
    catFill = ColorRole::GreenBg;
    catFg = ColorRole::Green;
  } else if (target.category == TargetCategory::Narrowband) {
    catFg = ColorRole::Gold;
  } else if (target.category == TargetCategory::BrightBino) {
    catFg = ColorRole::Green;
  }
  drawPill(state, 108, 68, 86, 18, 5, catFill, catFg,
           astroCategoryLabel(target.category), catFg);

  char statusBadge[20];
  if (state.locationConfigured && maxAltTonight < kMinTargetAltitudeDeg) {
    drawPill(state, 198, 68, 104, 18, 5, ColorRole::CoralBg, ColorRole::Coral,
             "Below Horizon", ColorRole::Coral);
  } else if (isDimmed) {
    snprintf(statusBadge, sizeof(statusBadge), "Bortle<=%u!", target.maxBortle);
    drawPill(state, 198, 68, 104, 18, 5, ColorRole::CoralBg, ColorRole::Coral,
             statusBadge, ColorRole::Coral);
  } else if (isHighlight) {
    drawPill(state, 198, 68, 104, 18, 5, ColorRole::GreenBg, ColorRole::Green,
             "Moon-Friendly", ColorRole::Green);
  } else {
    snprintf(statusBadge, sizeof(statusBadge), "B<=%u  Pk %.0fd",
             target.maxBortle, maxAltTonight);
    drawPill(state, 198, 68, 104, 18, 5, ColorRole::GreenBg, ColorRole::Green,
             statusBadge, ColorRole::Green);
  }

  // Favorite star toggle button
  const bool favorite = (state.favoriteMask & (1ULL << activeIdx)) != 0;
  drawPill(state, 266, 36, 36, 28, 7,
           favorite ? ColorRole::AmberBg : ColorRole::PillBg,
           favorite ? ColorRole::Gold : ColorRole::CardBorder,
           favorite ? "*" : "+", favorite ? ColorRole::Gold : ColorRole::Muted);

  char line[64];
  snprintf(line, sizeof(line), "RA %02.0f:%02.0f  Dec %+05.1f  Sky: B%u",
           floor(raHours), (raHours - floor(raHours)) * 60.0, decDegrees,
           state.settings.bortleClass);
  drawSmallText(state, line, 18, 94, isDimmed ? ColorRole::Muted : ColorRole::Text);

  if (maxAltTonight < kMinTargetAltitudeDeg && state.locationConfigured) {
    drawSmallText(state, "Below Horizon (<15 deg tonight)", 18, 110, ColorRole::Coral);
  } else {
    snprintf(line, sizeof(line), "Alt now: %+0.1f deg  (Peak %.0f deg)",
             altitude, maxAltTonight);
    drawSmallText(state, line, 18, 110,
                  isDimmed ? ColorRole::Muted
                           : (altitude >= kMinTargetAltitudeDeg
                                  ? ColorRole::Green
                                  : (altitude > 0 ? ColorRole::Gold : ColorRole::Muted)));
  }

  if (transitsTonight) {
    char transitText[16];
    astroFormatShortTime(transit, state.settings.use24Hour, transitText, sizeof(transitText));
    snprintf(line, sizeof(line), "Peak transit tonight: %s", transitText);
    drawSmallText(state, line, 18, 126, isDimmed ? ColorRole::Muted : ColorRole::Gold);
  } else {
    drawSmallText(state, "No transit during tonight's window", 18, 126,
                  ColorRole::Muted);
  }

  if (isDimmed) {
    snprintf(line, sizeof(line), "Dimmed: Bortle %u / Moon %.0f%%",
             state.settings.bortleClass, moonIllum);
    drawSmallText(state, line, 18, 146, ColorRole::Amber);
  } else if (isHighlight) {
    snprintf(line, sizeof(line), "Great pick under %.0f%% bright Moon", moonIllum);
    drawSmallText(state, line, 18, 146, ColorRole::Green);
  } else {
    snprintf(line, sizeof(line), "Recommended sky: Bortle <= %u", target.maxBortle);
    drawSmallText(state, line, 18, 146, ColorRole::Muted);
  }

  // Pager bar
  drawPill(state, 8, 174, 68, 30, 7, ColorRole::CardBg, ColorRole::CardBorder,
           "< Prev", ColorRole::Gold);
  if (visibleCount > 0) {
    snprintf(line, sizeof(line), "%u / %u visible", displayPos + 1, visibleCount);
  } else {
    snprintf(line, sizeof(line), "0 / %u visible", kTargetCount);
  }
  drawSmallText(state, line, 160, 189, ColorRole::Muted, MC_DATUM);
  drawPill(state, 244, 174, 68, 30, 7, ColorRole::CardBg, ColorRole::CardBorder,
           "Next >", ColorRole::Gold);

  nav(state);
}

void renderEvents(const AppState &state) {
  header(state, "Upcoming Events");
  const time_t now = time(nullptr);
  const uint8_t count = astroBuildUpcomingEvents(
      now, state.settings, state.locationConfigured, eventRowsScratch, kMaxUpcomingEvents);
  const uint8_t pageCount = max(
      static_cast<uint8_t>(1),
      static_cast<uint8_t>((count + kEventItemsPerPage - 1) / kEventItemsPerPage));
  const uint8_t page = min(state.eventPage, static_cast<uint8_t>(pageCount - 1));
  const uint8_t start = page * kEventItemsPerPage;

  drawCard(state, 8, 32, 304, 140, 8);
  char line[64];
  for (uint8_t i = 0; i < kEventItemsPerPage; ++i) {
    const uint8_t index = start + i;
    const int16_t y = 40 + i * 33;
    if (index >= count) break;
    if (i > 0) {
      display.drawFastHLine(16, y - 5, 288, themeColor(state, ColorRole::CardBorder));
    }
    const UpcomingEvent &event = eventRowsScratch[index];
    char dateText[16];
    astroFormatLocalTime(event.timestamp, dateText, sizeof(dateText), "%b %d");
    drawSmallText(state, event.name, 16, y,
                  event.visibleFromUser ? ColorRole::Text : ColorRole::Muted);
    drawSmallText(state, dateText, 304, y, ColorRole::Gold, TR_DATUM);

    if (event.shower) {
      snprintf(line, sizeof(line), "[%s] ZHR %u - %ud", event.regionTag, event.zhr,
               astroDaysUntil(event.timestamp, now));
    } else {
      snprintf(line, sizeof(line), "[%s] Eclipse - %ud", event.regionTag,
               astroDaysUntil(event.timestamp, now));
    }
    drawSmallText(state, line, 16, y + 13, ColorRole::Muted);
    drawSmallText(state, event.visibleFromUser ? "Visible" : "Not local", 304, y + 13,
                  event.visibleFromUser ? ColorRole::Green : ColorRole::Muted, TR_DATUM);
  }

  // Bottom bar: Prev / Alert or page / Next
  drawPill(state, 8, 178, 56, 26, 6, ColorRole::CardBg, ColorRole::CardBorder,
           "<", page > 0 ? ColorRole::Gold : ColorRole::Muted);

  if (state.dynamicEvent.valid) {
    snprintf(line, sizeof(line), "%s (%ud)", state.dynamicEvent.name,
             astroDaysUntil(state.dynamicEvent.timestamp, now));
    drawPill(state, 70, 178, 180, 26, 6, ColorRole::AmberBg, ColorRole::Gold,
             line, ColorRole::Gold);
  } else if (state.settings.eventsUrl[0] != '\0') {
    drawPill(state, 70, 178, 180, 26, 6, ColorRole::CardBg, ColorRole::CardBorder,
             "Tap to check comet alerts", ColorRole::Cyan);
  } else {
    snprintf(line, sizeof(line), "Page %u / %u", page + 1, pageCount);
    drawSmallText(state, line, 160, 191, ColorRole::Muted, MC_DATUM);
  }

  drawPill(state, 256, 178, 56, 26, 6, ColorRole::CardBg, ColorRole::CardBorder,
           ">", (page + 1 < pageCount) ? ColorRole::Gold : ColorRole::Muted);

  nav(state);
}

void renderSettings(const AppState &state) {
  header(state, "Settings");
  char line[64];

  // Section A: Location, Sky, Display & Brightness Card
  drawCard(state, 8, 30, 304, 112, 8);
  drawSmallText(state, "Location & Sky", 14, 36, ColorRole::Gold);
  if (state.locationConfigured) {
    snprintf(line, sizeof(line), "Lat %.2f Lon %.2f", state.settings.latitude,
             state.settings.longitude);
    drawSmallText(state, line, 14, 50, ColorRole::Text);
    snprintf(line, sizeof(line), "UTC %+.1fh  Bortle %u",
             state.settings.utcOffsetHours, state.settings.bortleClass);
    drawSmallText(state, line, 14, 63, ColorRole::Text);
  } else {
    drawSmallText(state, "Location not set", 14, 50, ColorRole::Muted);
    snprintf(line, sizeof(line), "Bortle %u  (set web)", state.settings.bortleClass);
    drawSmallText(state, line, 14, 63, ColorRole::Muted);
  }
  drawSmallText(state, "Web UI, Backup & OTA:", 14, 79, ColorRole::Muted);
  drawSmallText(state, "http://stargazer.local", 14, 92, ColorRole::Cyan);
  if (WiFi.status() == WL_CONNECTED) {
    snprintf(line, sizeof(line), "http://%s", WiFi.localIP().toString().c_str());
    drawSmallText(state, line, 14, 105, ColorRole::Cyan);
    snprintf(line, sizeof(line), "SSID: %.18s", WiFi.SSID().c_str());
    drawSmallText(state, line, 14, 122, ColorRole::Text);
  } else {
    drawSmallText(state, "(connect Wi-Fi for IP)", 14, 105, ColorRole::Muted);
    drawSmallText(state, "SSID: Offline", 14, 122, ColorRole::Muted);
  }

  // Right column interactive controls (4 clean rows)
  drawPill(state, 180, 35, 60, 24, 5, ColorRole::PillBg, ColorRole::Cyan,
           state.settings.useFahrenheit ? "F/mph" : "C/kmh", ColorRole::Cyan);
  drawPill(state, 244, 35, 60, 24, 5, ColorRole::PillBg, ColorRole::Cyan,
           state.settings.use24Hour ? "24-hr" : "12-hr", ColorRole::Cyan);

  char bortleLbl[12];
  snprintf(bortleLbl, sizeof(bortleLbl), "Bortle %u", state.settings.bortleClass);
  drawPill(state, 180, 62, 60, 24, 5, ColorRole::PillBg, ColorRole::Gold,
           bortleLbl, ColorRole::Gold);

  char blLbl[12];
  snprintf(blLbl, sizeof(blLbl), "BL %u%%", state.settings.backlightPct);
  drawPill(state, 244, 62, 60, 24, 5, ColorRole::PillBg, ColorRole::Gold,
           blLbl, ColorRole::Gold);

  drawPill(state, 180, 89, 60, 24, 5,
           state.settings.autoNightMode ? ColorRole::GreenBg : ColorRole::PillBg,
           state.settings.autoNightMode ? ColorRole::Green : ColorRole::Muted,
           state.settings.autoNightMode ? "Auto:ON" : "Auto:OF",
           state.settings.autoNightMode ? ColorRole::Green : ColorRole::Muted);
  drawPill(state, 244, 89, 60, 24, 5, ColorRole::PillBg, ColorRole::Gold,
           themeShortLabel(activeThemeId(state)), ColorRole::Gold);

  drawPill(state, 180, 116, 124, 21, 5, ColorRole::GreenBg, ColorRole::Green,
           "Refresh Now", ColorRole::Green);

  // Section B: Wi-Fi & Hardware Button Card
  drawCard(state, 8, 147, 304, 59, 8);
  drawSmallText(state, "Wi-Fi & Night Vision", 14, 154, ColorRole::Gold);
  drawSmallText(state, "BOOT tap: toggle Red", 14, 170, ColorRole::Muted);
  drawSmallText(state, "BOOT hold 3s: Wi-Fi AP", 14, 184, ColorRole::Muted);
  drawPill(state, 180, 157, 124, 38, 6, ColorRole::CoralBg, ColorRole::Coral,
           "Change Wi-Fi", ColorRole::Coral);

  nav(state);
}
}  // namespace

void uiInit() {
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);
  display.init();
  display.invertDisplay(false);  // ST7789_Init sends INVON by default; disable for true black/red
  display.setRotation(1);
  display.fillScreen(0x0000);

  touchSpi.begin(kTouchClkPin, kTouchMisoPin, kTouchMosiPin, kTouchCsPin);
  touch.begin(touchSpi);
  touch.setRotation(1);
}

void uiShowSetupScreen() {
  display.fillScreen(themeColor(kSetupScreenState, ColorRole::Bg));
  drawCard(kSetupScreenState, 16, 18, 288, 204, 10, ColorRole::Gold);
  drawFreeText(kSetupScreenState, &FreeSansBold12pt7b, "Wi-Fi Setup", kWidth / 2, 52,
               ColorRole::Text, MC_DATUM);
  drawSmallText(kSetupScreenState, "Connect to the Wi-Fi access point:", kWidth / 2, 86,
                ColorRole::Muted, MC_DATUM);
  drawFreeText(kSetupScreenState, &FreeSansBold9pt7b, "Stargazing-Setup", kWidth / 2, 114,
               ColorRole::Gold, MC_DATUM);
  drawSmallText(kSetupScreenState, "Then open in your browser:", kWidth / 2, 146,
                ColorRole::Muted, MC_DATUM);
  drawFreeText(kSetupScreenState, &FreeSansBold9pt7b, "192.168.4.1", kWidth / 2, 174,
               ColorRole::Green, MC_DATUM);
  drawSmallText(kSetupScreenState, "Enter your Wi-Fi SSID & password.", kWidth / 2, 202,
                ColorRole::Muted, MC_DATUM);
}

bool uiPollTouch(uint16_t &x, uint16_t &y) {
  if (!touch.tirqTouched() || !touch.touched()) {
    return false;
  }
  const uint32_t now = millis();
  if (now - lastTouchMs < kTouchDebounceMs) {
    return false;
  }
  const TS_Point p = touch.getPoint();
  if (p.z <= 0) {
    return false;
  }
  lastTouchMs = now;
  const long mappedX = map(p.x, kTouchRawXMin, kTouchRawXMax, 0, kWidth - 1);
  const long mappedY = map(p.y, kTouchRawYMin, kTouchRawYMax, 0, kHeight - 1);
  x = static_cast<uint16_t>(constrain(mappedX, 0L, static_cast<long>(kWidth - 1)));
  y = static_cast<uint16_t>(constrain(mappedY, 0L, static_cast<long>(kHeight - 1)));
  Serial.printf("Touch raw=(%d, %d, z=%d) -> screen=(%u, %u)\n", p.x, p.y, p.z, x, y);
  return true;
}

void uiRender(const AppState &state) {
  display.fillScreen(themeColor(state, ColorRole::Bg));
  switch (state.screen) {
    case AppScreen::Tonight: renderTonight(state); break;
    case AppScreen::Targets: renderTargets(state); break;
    case AppScreen::Events: renderEvents(state); break;
    case AppScreen::Settings: renderSettings(state); break;
  }
}

void uiUpdateClock(const AppState &state) {
  drawHeaderClock(state);
}

UiAction uiHandleTouch(AppState &state, uint16_t x, uint16_t y) {
  if (y >= kNavTop) {
    state.screen =
        static_cast<AppScreen>(min(static_cast<uint8_t>(3), static_cast<uint8_t>(x / 80)));
    if (state.screen == AppScreen::Events) return UiAction::FetchEvents;
    return UiAction::None;
  }

  switch (state.screen) {
    case AppScreen::Tonight:
      if (state.weather.valid && state.weather.nightCount > 0) {
        const uint8_t baseIdx = astroActiveNightIndex(state.weather, time(nullptr));
        const uint8_t availableDays =
            (state.weather.nightCount > baseIdx) ? (state.weather.nightCount - baseIdx) : 1;
        if (y >= 26 && y <= 52) {
          if (x <= 40 && state.selectedDayIndex > 0) {
            --state.selectedDayIndex;
            state.selectedWeatherBar = 0;
          } else if (x >= 280 && state.selectedDayIndex + 1 < availableDays) {
            ++state.selectedDayIndex;
            state.selectedWeatherBar = 0;
          } else if (x > 40 && x < 200 && state.selectedDayIndex > 0) {
            state.selectedDayIndex = 0;
            state.selectedWeatherBar = 0;
          }
          break;
        }
        const uint8_t relIdx = min(state.selectedDayIndex, static_cast<uint8_t>(availableDays - 1));
        const uint8_t dayIdx = baseIdx + relIdx;
        if (y >= 116 && y < 136) {
          const int8_t primeIdx = state.weather.nights[dayIdx].primeTargetIndex;
          if (primeIdx >= 0 && primeIdx < kTargetCount) {
            state.targetIndex = static_cast<uint8_t>(primeIdx);
            state.screen = AppScreen::Targets;
          }
          break;
        }
        if (y >= 136 && y < kNavTop && x >= 14 && x <= 306) {
          const uint8_t bins = state.weather.nights[dayIdx].binCount;
          if (bins > 0) {
            const uint16_t relX = (x > 16) ? (x - 16) : 0;
            state.selectedWeatherBar =
                min(static_cast<uint8_t>(bins - 1),
                    static_cast<uint8_t>((relX * bins) / 288));
          }
        }
      }
      break;

    case AppScreen::Targets: {
      const time_t now = time(nullptr);
      uint8_t visible[kTargetCount];
      const uint8_t visibleCount = astroBuildVisibleTargets(state, now, visible, kTargetCount);
      uint8_t pos = 0;
      bool found = false;
      for (uint8_t i = 0; i < visibleCount; ++i) {
        if (visible[i] == state.targetIndex) {
          pos = i;
          found = true;
          break;
        }
      }
      if (!found && visibleCount > 0) {
        state.targetIndex = visible[0];
        pos = 0;
      }

      if (y >= 32 && y <= 82 && x >= 260) {
        state.favoriteMask ^= (1ULL << state.targetIndex);
        return UiAction::SaveFavorites;
      }
      if (y >= 168 && y < kNavTop && visibleCount > 0) {
        if (x < 90) {
          pos = (pos + visibleCount - 1) % visibleCount;
          state.targetIndex = visible[pos];
        } else if (x > 230) {
          pos = (pos + 1) % visibleCount;
          state.targetIndex = visible[pos];
        }
      }
      break;
    }

    case AppScreen::Events: {
      const uint8_t count = astroBuildUpcomingEvents(
          time(nullptr), state.settings, state.locationConfigured,
          eventRowsScratch, kMaxUpcomingEvents);
      const uint8_t pages = max(
          static_cast<uint8_t>(1),
          static_cast<uint8_t>((count + kEventItemsPerPage - 1) / kEventItemsPerPage));
      if (y >= 172 && y < kNavTop && x >= 70 && x <= 250 &&
          state.settings.eventsUrl[0] != '\0') {
        return UiAction::FetchEvents;
      }
      if (x < 70 && state.eventPage > 0) {
        --state.eventPage;
      } else if (x > 250 && state.eventPage + 1 < pages) {
        ++state.eventPage;
      }
      break;
    }

    case AppScreen::Settings:
      if (x >= 176 && y >= 32 && y <= 60) {
        return (x < 242) ? UiAction::ToggleUnits : UiAction::ToggleTimeFormat;
      }
      if (x >= 176 && y >= 61 && y <= 87) {
        return (x < 242) ? UiAction::CycleBortle : UiAction::CycleBrightness;
      }
      if (x >= 176 && y >= 88 && y <= 114) {
        return (x < 242) ? UiAction::ToggleAutoNight : UiAction::CycleTheme;
      }
      if (x >= 176 && y >= 115 && y <= 142) {
        return UiAction::RefreshWeather;
      }
      if (x >= 176 && y >= 147 && y <= 206) {
        return UiAction::ChangeWifi;
      }
      break;
  }
  return UiAction::None;
}
