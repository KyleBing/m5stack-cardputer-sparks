#include <Adafruit_GFX.h>
#include <cstdio>
#include <Fonts/DigitalWF12pt7b.h>
#include <Fonts/DigitalWF24pt7b.h>
#include <Fonts/DigitalWF32pt7b.h>
#include <Fonts/DigitalWF48pt7b.h>
#include <Fonts/DigitalWF9pt7b.h>
#include <Fonts/FreeMono12pt7b.h>
#include <Fonts/FreeMono18pt7b.h>
#include <Fonts/FreeMono24pt7b.h>
#include <Fonts/FreeMono9pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeMonoBold24pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeMonoBoldOblique12pt7b.h>
#include <Fonts/FreeMonoBoldOblique18pt7b.h>
#include <Fonts/FreeMonoBoldOblique24pt7b.h>
#include <Fonts/FreeMonoBoldOblique9pt7b.h>
#include <Fonts/FreeMonoOblique12pt7b.h>
#include <Fonts/FreeMonoOblique18pt7b.h>
#include <Fonts/FreeMonoOblique24pt7b.h>
#include <Fonts/FreeMonoOblique9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSans24pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBoldOblique12pt7b.h>
#include <Fonts/FreeSansBoldOblique18pt7b.h>
#include <Fonts/FreeSansBoldOblique24pt7b.h>
#include <Fonts/FreeSansBoldOblique9pt7b.h>
#include <Fonts/FreeSansOblique12pt7b.h>
#include <Fonts/FreeSansOblique18pt7b.h>
#include <Fonts/FreeSansOblique24pt7b.h>
#include <Fonts/FreeSansOblique9pt7b.h>
#include <Fonts/FreeSerif12pt7b.h>
#include <Fonts/FreeSerif18pt7b.h>
#include <Fonts/FreeSerif24pt7b.h>
#include <Fonts/FreeSerif9pt7b.h>
#include <Fonts/FreeSerifBold12pt7b.h>
#include <Fonts/FreeSerifBold18pt7b.h>
#include <Fonts/FreeSerifBold24pt7b.h>
#include <Fonts/FreeSerifBold9pt7b.h>
#include <Fonts/FreeSerifBoldItalic12pt7b.h>
#include <Fonts/FreeSerifBoldItalic18pt7b.h>
#include <Fonts/FreeSerifBoldItalic24pt7b.h>
#include <Fonts/FreeSerifBoldItalic9pt7b.h>
#include <Fonts/FreeSerifItalic12pt7b.h>
#include <Fonts/FreeSerifItalic18pt7b.h>
#include <Fonts/FreeSerifItalic24pt7b.h>
#include <Fonts/FreeSerifItalic9pt7b.h>
#include <Fonts/Org_01.h>
#include <Fonts/Picopixel.h>
#include <Fonts/Tiny3x3a2pt7b.h>
#include <Fonts/TomThumb.h>

// 独立编译单元：避开 M5GFX fonts:: 与 Adafruit 全局 GFXfont 同名冲突
struct Ls027GfxFontItem {
    const char* name;
    const GFXfont* font;
    uint8_t text_size;
};

static const Ls027GfxFontItem kFonts[] = {
    {"Classic 5x7 1x", nullptr, 1},
    {"Classic 5x7 2x", nullptr, 2},
    {"Classic 5x7 3x", nullptr, 3},
    {"Classic 5x7 4x", nullptr, 4},
    {"DigitalWF9", &DigitalWF9pt7b, 1},
    {"DigitalWF12", &DigitalWF12pt7b, 1},
    {"DigitalWF24", &DigitalWF24pt7b, 1},
    {"DigitalWF32", &DigitalWF32pt7b, 1},
    {"DigitalWF48", &DigitalWF48pt7b, 1},
    {"FreeMono9", &FreeMono9pt7b, 1},
    {"FreeMono12", &FreeMono12pt7b, 1},
    {"FreeMono18", &FreeMono18pt7b, 1},
    {"FreeMono24", &FreeMono24pt7b, 1},
    {"FreeMonoBold9", &FreeMonoBold9pt7b, 1},
    {"FreeMonoBold12", &FreeMonoBold12pt7b, 1},
    {"FreeMonoBold18", &FreeMonoBold18pt7b, 1},
    {"FreeMonoBold24", &FreeMonoBold24pt7b, 1},
    {"FreeMonoOblique9", &FreeMonoOblique9pt7b, 1},
    {"FreeMonoOblique12", &FreeMonoOblique12pt7b, 1},
    {"FreeMonoOblique18", &FreeMonoOblique18pt7b, 1},
    {"FreeMonoOblique24", &FreeMonoOblique24pt7b, 1},
    {"FreeMonoBoldOblique9", &FreeMonoBoldOblique9pt7b, 1},
    {"FreeMonoBoldOblique12", &FreeMonoBoldOblique12pt7b, 1},
    {"FreeMonoBoldOblique18", &FreeMonoBoldOblique18pt7b, 1},
    {"FreeMonoBoldOblique24", &FreeMonoBoldOblique24pt7b, 1},
    {"FreeSans9", &FreeSans9pt7b, 1},
    {"FreeSans12", &FreeSans12pt7b, 1},
    {"FreeSans18", &FreeSans18pt7b, 1},
    {"FreeSans24", &FreeSans24pt7b, 1},
    {"FreeSansBold9", &FreeSansBold9pt7b, 1},
    {"FreeSansBold12", &FreeSansBold12pt7b, 1},
    {"FreeSansBold18", &FreeSansBold18pt7b, 1},
    {"FreeSansBold24", &FreeSansBold24pt7b, 1},
    {"FreeSansOblique9", &FreeSansOblique9pt7b, 1},
    {"FreeSansOblique12", &FreeSansOblique12pt7b, 1},
    {"FreeSansOblique18", &FreeSansOblique18pt7b, 1},
    {"FreeSansOblique24", &FreeSansOblique24pt7b, 1},
    {"FreeSansBoldOblique9", &FreeSansBoldOblique9pt7b, 1},
    {"FreeSansBoldOblique12", &FreeSansBoldOblique12pt7b, 1},
    {"FreeSansBoldOblique18", &FreeSansBoldOblique18pt7b, 1},
    {"FreeSansBoldOblique24", &FreeSansBoldOblique24pt7b, 1},
    {"FreeSerif9", &FreeSerif9pt7b, 1},
    {"FreeSerif12", &FreeSerif12pt7b, 1},
    {"FreeSerif18", &FreeSerif18pt7b, 1},
    {"FreeSerif24", &FreeSerif24pt7b, 1},
    {"FreeSerifBold9", &FreeSerifBold9pt7b, 1},
    {"FreeSerifBold12", &FreeSerifBold12pt7b, 1},
    {"FreeSerifBold18", &FreeSerifBold18pt7b, 1},
    {"FreeSerifBold24", &FreeSerifBold24pt7b, 1},
    {"FreeSerifItalic9", &FreeSerifItalic9pt7b, 1},
    {"FreeSerifItalic12", &FreeSerifItalic12pt7b, 1},
    {"FreeSerifItalic18", &FreeSerifItalic18pt7b, 1},
    {"FreeSerifItalic24", &FreeSerifItalic24pt7b, 1},
    {"FreeSerifBoldItalic9", &FreeSerifBoldItalic9pt7b, 1},
    {"FreeSerifBoldItalic12", &FreeSerifBoldItalic12pt7b, 1},
    {"FreeSerifBoldItalic18", &FreeSerifBoldItalic18pt7b, 1},
    {"FreeSerifBoldItalic24", &FreeSerifBoldItalic24pt7b, 1},
    {"Org_01", &Org_01, 1},
    {"Picopixel", &Picopixel, 1},
    {"Tiny3x3", &Tiny3x3a2pt7b, 1},
    {"TomThumb", &TomThumb, 1},
};

static constexpr int kFontCount = static_cast<int>(sizeof(kFonts) / sizeof(kFonts[0]));

int ls027GfxFontCount() {
    return kFontCount;
}

const char* ls027GfxFontName(const int index) {
    if (index < 0 || index >= kFontCount) {
        return "";
    }
    return kFonts[index].name;
}

const GFXfont* ls027GfxFont(const int index) {
    if (index < 0 || index >= kFontCount) {
        return nullptr;
    }
    return kFonts[index].font;
}

uint8_t ls027GfxFontSize(const int index) {
    if (index < 0 || index >= kFontCount) {
        return 1;
    }
    return kFonts[index].text_size;
}

void ls027GfxResetText(Adafruit_GFX& lcd) {
    lcd.setFont(nullptr);
    lcd.setTextSize(1);
    lcd.setTextWrap(true);
    lcd.setTextColor(0);
}

void ls027GfxDrawFontPage(Adafruit_GFX& lcd, const int index, const int width, const int height) {
    const int safe = (index < 0 || index >= kFontCount) ? 0 : index;
    const Ls027GfxFontItem& item = kFonts[safe];
    lcd.fillScreen(1);
    ls027GfxResetText(lcd);
    char title[40];
    snprintf(title, sizeof(title), "%d/%d  %s", safe + 1, kFontCount, item.name);
    lcd.setCursor(8, 8);
    lcd.print(title);

    lcd.setFont(item.font);
    lcd.setTextSize(item.text_size);
    lcd.setTextWrap(true);
    int y = 40;
    const int advance = (item.font != nullptr ? item.font->yAdvance : 8) * item.text_size;
    if (item.font != nullptr) {
        y += advance;
    }
    lcd.setCursor(8, y);
    lcd.print("0123456789");
    y += advance + 6;
    lcd.setCursor(8, y);
    lcd.print("The quick brown fox jumps over the lazy dog");
    y += advance * 2 + 6;
    if (y < height - 28) {
        lcd.setCursor(8, y);
        lcd.print("Aa Bb Cc 0123 :.-");
    }

    ls027GfxResetText(lcd);
    lcd.setCursor(8, height - 16);
    lcd.print("[] / arrows: next font");
    (void)width;
}
