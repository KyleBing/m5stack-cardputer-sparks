#include "app_ls027.h"
#include "app_common.h"
#include "app_ex_i2c.h"
#include "app_header.h"
#include <Adafruit_SharpMem.h>
#include <SPI.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>

int ls027GfxFontCount();
const char* ls027GfxFontName(int index);
void ls027GfxResetText(Adafruit_GFX& lcd);
void ls027GfxDrawFontPage(Adafruit_GFX& lcd, int index, int width, int height);

namespace {

// Cardputer-ADV EXT14：与 microSD / CC1101 共用 SCK/MOSI，片选独立
static constexpr int LS027_SCK = 40;  // EXT #7
static constexpr int LS027_MISO = 39; // EXT #11，屏不读，SPI 仍须初始化
static constexpr int LS027_MOSI = 14; // EXT #9
static constexpr int LS027_CS = 5;    // EXT #13 G5，SCS 高有效
static constexpr int LS027_DISP = 6;  // EXT #5 G6，高电平点亮
static constexpr int LS027_SD_CS = 12;
static constexpr int LS027_CC_CS = 13; // 避免 CC1101 误选
static constexpr uint16_t LS027_W = 400;
static constexpr uint16_t LS027_H = 240;
static constexpr uint32_t LS027_SPI_HZ = 2000000;
static constexpr uint32_t LS027_VCOM_MS = 500;
static constexpr uint32_t LS027_CLOCK_MS = 200;
static constexpr uint32_t LS027_BLANK_IDLE_MS = 10000; // 无按键后关闭自带屏
static constexpr int LS027_HELP_LINES = 25;
static constexpr int LS027_PX_GAP = 1; // 点阵字相邻点之间留 1px
static constexpr int LS027_CLOCK_DOT_MIN = 1;
static constexpr int LS027_CLOCK_DOT_MAX = 7; // 再大 HH:MM:SS 会超出屏宽
static constexpr int LS027_CLASSIC_W = 6; // Adafruit 默认字体步进
static constexpr int LS027_CLASSIC_H = 8;
static constexpr int LS027_BLACK = 0;
static constexpr int LS027_WHITE = 1;
static constexpr uint32_t LS027_ANIM_MS = 45;
static constexpr int SNOW_COUNT = 72;
static constexpr int SPARK_COUNT = 48;
static constexpr int BURST_SPARKS = 16;
static constexpr int LS027_BPL = LS027_W / 8;
static constexpr int LS027_BUF_BYTES = (LS027_W * LS027_H) / 8;
static constexpr uint8_t LS027_WRITECMD = 0x01; // 与 Adafruit SharpMem 相同，LSB first
static constexpr uint8_t LS027_VCOM_BIT = 0x02;
static constexpr uint8_t LS027_CLEAR_BIT = 0x04;
static constexpr int LIVE_ROW_DISP = 3;
static constexpr int LIVE_ROW_PAT = 4;
static constexpr int LIVE_ROW_VCOM = 5;
static constexpr int LIVE_ROW_STAT = 6;

enum class Ls027View : uint8_t {
    Live = 0,
    Wire,
};

enum class Ls027Pattern : uint8_t {
    Fonts = 0,
    PxStopwatch,
    PxTimer,
    PxClock,
    Test,
};

enum class Ls027Test : uint8_t {
    Grid = 0,
    Check1,
    Check2,
    Check4,
    SolidBlack,
    SolidSplit,
    Snow,
    Fireworks,
    Bars,
    Count,
};

struct SnowFlake {
    int16_t x;
    int16_t y;
    int8_t drift;
    uint8_t speed;
    uint8_t size;
};

struct Spark {
    int16_t x;
    int16_t y;
    int8_t vx;
    int8_t vy;
    uint8_t life;
};

static SPIClass g_ls027_spi(FSPI);
static Adafruit_SharpMem g_lcd(&g_ls027_spi, LS027_CS, LS027_W, LS027_H, LS027_SPI_HZ);

static bool g_begun = false;
static bool g_ok = false;
static bool g_app_open = false;
static bool g_disp_on = false;
static bool g_help_visible = false;
static bool g_display_blanked = false;
static uint8_t g_saved_brightness = 30;
static uint32_t g_last_input_ms = 0;
static int g_help_page = 0;
static Ls027View g_view = Ls027View::Live;
static Ls027Pattern g_pattern = Ls027Pattern::Fonts;
static bool g_cleared = false;
static uint16_t g_refresh_count = 0;
static uint32_t g_last_vcom_ms = 0;
static char g_status_msg[32] = "not init";
static uint8_t g_vcom = LS027_VCOM_BIT;
static uint8_t* g_sent_buf = nullptr;
static bool g_sent_valid = false;
static bool g_live_drawn = false;
static bool g_drawn_disp_on = false;
static Ls027Pattern g_drawn_pattern = Ls027Pattern::Fonts;
static uint16_t g_drawn_refresh_count = 0;
static char g_drawn_status[32] = "";
static int g_font_index = 0;
static int g_clock_sec = -1;
static int g_clock_dot = 4;
static uint32_t g_last_clock_ms = 0;
enum class PxTimerPhase : uint8_t {
    Setup = 0,
    Running,
    Paused,
    Done,
};
static uint8_t g_px_glyphs[128][5];
static bool g_px_glyphs_ready = false;
static bool g_pxsw_running = false;
static uint32_t g_pxsw_accum_ms = 0;
static uint32_t g_pxsw_start_ms = 0;
static PxTimerPhase g_tm_phase = PxTimerPhase::Setup;
static int g_tm_fields[3] = {0, 5, 0}; // h m s
static int g_tm_field = 1;
static uint32_t g_tm_end_ms = 0;
static uint32_t g_tm_remain_ms = 0;
static uint32_t g_tm_drawn_sec = 0xFFFFFFFFu;
static uint8_t g_tm_beeps = 0;
static uint32_t g_tm_next_beep_ms = 0;

static Ls027Test g_test = Ls027Test::Grid;
static bool g_test_invert = false;
static bool g_sent_inverted = false;
static uint32_t g_last_anim_ms = 0;
static SnowFlake g_snow[SNOW_COUNT];
static Spark g_sparks[SPARK_COUNT];
static uint8_t g_firework_cooldown = 0;
static const int8_t kBurstDx[BURST_SPARKS] = {3, 2, 0, -2, -3, -2, 0, 2, 3, 1, -1, -3, -3, -1, 1, 3};
static const int8_t kBurstDy[BURST_SPARKS] = {0, 2, 3, 2, 0, -2, -3, -2, 1, 3, 3, 1, -1, -3, -3, -1};

static char lowerKey(const char raw) {
    if (raw >= 'A' && raw <= 'Z') {
        return static_cast<char>(raw - 'A' + 'a');
    }
    return raw;
}

static void setLs027Status(const char* msg) {
    strncpy(g_status_msg, msg, sizeof(g_status_msg) - 1);
    g_status_msg[sizeof(g_status_msg) - 1] = '\0';
}

static void holdOtherSpiCsIdle() {
    pinMode(LS027_SD_CS, OUTPUT);
    digitalWrite(LS027_SD_CS, HIGH);
    pinMode(LS027_CC_CS, OUTPUT);
    digitalWrite(LS027_CC_CS, HIGH);
}

static void setDispPin(const bool on) {
    pinMode(LS027_DISP, OUTPUT);
    digitalWrite(LS027_DISP, on ? HIGH : LOW);
    g_disp_on = on;
}

static void idleChipSelect() {
    pinMode(LS027_CS, OUTPUT);
    digitalWrite(LS027_CS, LOW);
}

static void ensureLs027Spi() {
    holdOtherSpiCsIdle();
    g_ls027_spi.begin(LS027_SCK, LS027_MISO, LS027_MOSI, -1);
}

static void resetLcdText() {
    ls027GfxResetText(g_lcd);
}

static const char* patternName(const Ls027Pattern pattern) {
    switch (pattern) {
        case Ls027Pattern::PxStopwatch:
            return "PXSW";
        case Ls027Pattern::PxTimer:
            return "TIMER";
        case Ls027Pattern::PxClock:
            return "PXCLK";
        case Ls027Pattern::Test:
            return "TEST";
        case Ls027Pattern::Fonts:
        default:
            return "FONTS";
    }
}

static int randRange(const int lo, const int hi) {
    if (hi <= lo) {
        return lo;
    }
    return lo + static_cast<int>(random(hi - lo + 1));
}

static void drawGridPattern() {
    g_lcd.clearDisplayBuffer();
    g_lcd.drawRect(0, 0, LS027_W, LS027_H, LS027_BLACK);
    g_lcd.drawRect(2, 2, LS027_W - 4, LS027_H - 4, LS027_BLACK);
    for (int16_t x = 20; x < static_cast<int16_t>(LS027_W); x += 20) {
        g_lcd.drawFastVLine(x, 0, LS027_H, LS027_BLACK);
    }
    for (int16_t y = 20; y < static_cast<int16_t>(LS027_H); y += 20) {
        g_lcd.drawFastHLine(0, y, LS027_W, LS027_BLACK);
    }
    g_lcd.fillRect(70, 78, 260, 84, LS027_WHITE);
    g_lcd.drawRect(70, 78, 260, 84, LS027_BLACK);
    g_lcd.setTextColor(LS027_BLACK);
    g_lcd.setTextSize(3);
    g_lcd.setCursor(92, 92);
    g_lcd.print("LS027");
    g_lcd.setTextSize(2);
    g_lcd.setCursor(88, 128);
    g_lcd.print("400 x 240");
}

static void drawCheckerPattern(const int cell) {
    uint8_t* buf = g_lcd.getBuffer();
    if (buf == nullptr) {
        return;
    }
    g_lcd.clearDisplayBuffer();
    if (cell <= 1) {
        // 1 = 白，0 = 黑；偶行 0xAA、奇行 0x55，得到 1×1 相间
        for (int y = 0; y < LS027_H; ++y) {
            memset(buf + y * (LS027_W / 8), (y & 1) ? 0x55 : 0xAA, LS027_W / 8);
        }
        return;
    }
    for (int y = 0; y < LS027_H; y += cell) {
        for (int x = 0; x < LS027_W; x += cell) {
            if (((x / cell) + (y / cell)) & 1) {
                g_lcd.fillRect(x, y, cell, cell, LS027_BLACK);
            }
        }
    }
}

static void drawSolidBlack() {
    uint8_t* buf = g_lcd.getBuffer();
    if (buf == nullptr) {
        return;
    }
    memset(buf, 0x00, (LS027_W * LS027_H) / 8);
}

static void drawSolidSplit() {
    g_lcd.clearDisplayBuffer();
    g_lcd.fillRect(0, 0, LS027_W / 2, LS027_H, LS027_BLACK);
    g_lcd.fillRect(0, LS027_H / 2, LS027_W, LS027_H / 2, LS027_BLACK);
    g_lcd.fillRect(0, LS027_H / 2, LS027_W / 2, LS027_H / 2, LS027_WHITE);
}

static void drawBarsPattern() {
    g_lcd.clearDisplayBuffer();
    for (int x = 0; x < LS027_W; x += 16) {
        if ((x / 16) & 1) {
            g_lcd.fillRect(x, 0, 16, LS027_H, LS027_BLACK);
        }
    }
    g_lcd.fillRect(0, 100, LS027_W, 40, LS027_WHITE);
    g_lcd.setTextColor(LS027_BLACK);
    g_lcd.setTextSize(3);
    g_lcd.setCursor(70, 108);
    g_lcd.print("MEMORY LCD");
}

static void resetSnowFlake(SnowFlake& flake, const bool anywhere) {
    flake.x = static_cast<int16_t>(randRange(0, LS027_W - 1));
    flake.y = anywhere ? static_cast<int16_t>(randRange(0, LS027_H - 1))
                       : static_cast<int16_t>(-randRange(2, 24));
    flake.drift = static_cast<int8_t>(randRange(-1, 1));
    flake.speed = static_cast<uint8_t>(randRange(1, 3));
    flake.size = static_cast<uint8_t>(randRange(1, 3));
}

static void initSnow() {
    randomSeed(millis());
    for (int i = 0; i < SNOW_COUNT; ++i) {
        resetSnowFlake(g_snow[i], true);
    }
}

static void drawSnowFlake(const SnowFlake& flake) {
    if (flake.size <= 1) {
        g_lcd.drawPixel(flake.x, flake.y, LS027_BLACK);
        return;
    }
    g_lcd.fillRect(flake.x, flake.y, flake.size, flake.size, LS027_BLACK);
    if (flake.size >= 3) {
        g_lcd.drawPixel(flake.x + 1, flake.y - 1, LS027_BLACK);
        g_lcd.drawPixel(flake.x + 1, flake.y + flake.size, LS027_BLACK);
        g_lcd.drawPixel(flake.x - 1, flake.y + 1, LS027_BLACK);
        g_lcd.drawPixel(flake.x + flake.size, flake.y + 1, LS027_BLACK);
    }
}

static void stepSnow() {
    for (int i = 0; i < SNOW_COUNT; ++i) {
        SnowFlake& flake = g_snow[i];
        flake.y = static_cast<int16_t>(flake.y + flake.speed);
        flake.x = static_cast<int16_t>(flake.x + flake.drift);
        if ((g_refresh_count + i) % 11 == 0) {
            flake.drift = static_cast<int8_t>(randRange(-1, 1));
        }
        if (flake.y >= LS027_H || flake.x < -4 || flake.x >= LS027_W + 4) {
            resetSnowFlake(flake, false);
        }
    }
}

static void drawSnowFrame() {
    g_lcd.clearDisplayBuffer();
    g_lcd.fillRect(0, LS027_H - 8, LS027_W, 8, LS027_BLACK);
    for (int i = 0; i < SNOW_COUNT; ++i) {
        drawSnowFlake(g_snow[i]);
    }
}

static void clearSparks() {
    for (int i = 0; i < SPARK_COUNT; ++i) {
        g_sparks[i].life = 0;
    }
}

static Spark* allocSpark() {
    for (int i = 0; i < SPARK_COUNT; ++i) {
        if (g_sparks[i].life == 0) {
            return &g_sparks[i];
        }
    }
    return nullptr;
}

static void spawnRocket() {
    Spark* spark = allocSpark();
    if (spark == nullptr) {
        return;
    }
    spark->x = static_cast<int16_t>(randRange(40, LS027_W - 40));
    spark->y = LS027_H - 10;
    spark->vx = static_cast<int8_t>(randRange(-1, 1));
    spark->vy = static_cast<int8_t>(-randRange(5, 8));
    spark->life = 40;
}

static void explodeAt(const int16_t x, const int16_t y) {
    for (int i = 0; i < BURST_SPARKS; ++i) {
        Spark* spark = allocSpark();
        if (spark == nullptr) {
            return;
        }
        spark->x = x;
        spark->y = y;
        spark->vx = kBurstDx[i];
        spark->vy = kBurstDy[i];
        spark->life = static_cast<uint8_t>(randRange(10, 18));
    }
}

static void initFireworks() {
    randomSeed(millis());
    clearSparks();
    g_firework_cooldown = 0;
    spawnRocket();
    spawnRocket();
}

static void stepFireworks() {
    bool any_rocket = false;
    for (int i = 0; i < SPARK_COUNT; ++i) {
        Spark& spark = g_sparks[i];
        if (spark.life == 0) {
            continue;
        }
        spark.x = static_cast<int16_t>(spark.x + spark.vx);
        spark.y = static_cast<int16_t>(spark.y + spark.vy);
        if (spark.vy < 0 && spark.life > 18) {
            // 上升火箭
            any_rocket = true;
            spark.life--;
            if (spark.life <= 22 || spark.y < 28) {
                const int16_t x = spark.x;
                const int16_t y = spark.y;
                spark.life = 0;
                explodeAt(x, y);
            }
            continue;
        }
        spark.vy = static_cast<int8_t>(spark.vy + 1);
        spark.life--;
        if (spark.x < 0 || spark.x >= LS027_W || spark.y >= LS027_H) {
            spark.life = 0;
        }
    }
    if (g_firework_cooldown > 0) {
        g_firework_cooldown--;
    } else if (!any_rocket) {
        spawnRocket();
        if (random(2) == 0) {
            spawnRocket();
        }
        g_firework_cooldown = 8;
    }
}

static void drawFireworksFrame() {
    g_lcd.clearDisplayBuffer();
    g_lcd.fillRect(0, LS027_H - 6, LS027_W, 6, LS027_BLACK);
    for (int i = 0; i < SPARK_COUNT; ++i) {
        const Spark& spark = g_sparks[i];
        if (spark.life == 0) {
            continue;
        }
        g_lcd.fillRect(spark.x, spark.y, 2, 2, LS027_BLACK);
        if (spark.vy < 0 && spark.life > 18) {
            g_lcd.drawFastVLine(spark.x, spark.y + 2, 6, LS027_BLACK);
        }
    }
}

static const char* testName(const Ls027Test test) {
    switch (test) {
        case Ls027Test::Check1:
            return "1x1";
        case Ls027Test::Check2:
            return "2x2";
        case Ls027Test::Check4:
            return "4x4";
        case Ls027Test::SolidBlack:
            return "BLACK";
        case Ls027Test::SolidSplit:
            return "SPLIT";
        case Ls027Test::Snow:
            return "SNOW";
        case Ls027Test::Fireworks:
            return "FIREWORK";
        case Ls027Test::Bars:
            return "BARS";
        case Ls027Test::Grid:
        default:
            return "GRID";
    }
}

static void drawTestPage() {
    resetLcdText();
    switch (g_test) {
        case Ls027Test::Check1:
            drawCheckerPattern(1);
            break;
        case Ls027Test::Check2:
            drawCheckerPattern(2);
            break;
        case Ls027Test::Check4:
            drawCheckerPattern(4);
            break;
        case Ls027Test::SolidBlack:
            drawSolidBlack();
            break;
        case Ls027Test::SolidSplit:
            drawSolidSplit();
            break;
        case Ls027Test::Snow:
            initSnow();
            drawSnowFrame();
            break;
        case Ls027Test::Fireworks:
            initFireworks();
            drawFireworksFrame();
            break;
        case Ls027Test::Bars:
            drawBarsPattern();
            break;
        case Ls027Test::Grid:
        default:
            drawGridPattern();
            break;
    }
}

static bool isTestAnim() {
    return g_pattern == Ls027Pattern::Test &&
           (g_test == Ls027Test::Snow || g_test == Ls027Test::Fireworks);
}

static void setTestStatus() {
    char msg[24];
    snprintf(msg, sizeof(msg), "%d/%d %s%s", static_cast<int>(g_test) + 1,
             static_cast<int>(Ls027Test::Count), testName(g_test), g_test_invert ? " inv" : "");
    setLs027Status(msg);
}

static bool readLs027Time(struct tm& out, const char*& source) {
    applyLocalTimezone();
    if (M5.Rtc.isEnabled()) {
        const m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
        if (dt.date.year >= 2020) {
            struct tm utc{};
            utc.tm_year = dt.date.year - 1900;
            utc.tm_mon = dt.date.month - 1;
            utc.tm_mday = dt.date.date;
            utc.tm_hour = dt.time.hours;
            utc.tm_min = dt.time.minutes;
            utc.tm_sec = dt.time.seconds;
            utc.tm_isdst = 0;
            setenv("TZ", "GMT0", 1);
            tzset();
            const time_t epoch = mktime(&utc);
            applyLocalTimezone();
            if (epoch > 1600000000 && localtime_r(&epoch, &out) != nullptr) {
                source = "RTC";
                return true;
            }
        }
    }
    const time_t now = time(nullptr);
    if (now > 1600000000) {
        localtime_r(&now, &out);
        source = "NTP";
        return true;
    }
    source = "none";
    return false;
}

static void drawFontPage() {
    g_lcd.clearDisplayBuffer();
    ls027GfxDrawFontPage(g_lcd, g_font_index, LS027_W, LS027_H);
}

static void ensurePixelGlyphs() {
    if (g_px_glyphs_ready) {
        return;
    }
    GFXcanvas1 glyph(8, 8);
    if (glyph.getBuffer() == nullptr) {
        return;
    }
    for (int ch = 32; ch < 127; ++ch) {
        glyph.fillScreen(0);
        glyph.drawChar(0, 0, static_cast<unsigned char>(ch), 1, 0, 1);
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = 0;
            for (int row = 0; row < 8; ++row) {
                if (glyph.getPixel(col, row)) {
                    bits |= static_cast<uint8_t>(1u << row);
                }
            }
            g_px_glyphs[ch][col] = bits;
        }
    }
    g_px_glyphs_ready = true;
}

static int pixelTextWidth(const char* text, const int dot = 3) {
    const int n = static_cast<int>(strlen(text));
    if (n == 0) {
        return 0;
    }
    return (n * LS027_CLASSIC_W - 1) * (dot + LS027_PX_GAP) - LS027_PX_GAP;
}

static int pixelTextHeight(const int dot = 3) {
    return 7 * (dot + LS027_PX_GAP) - LS027_PX_GAP;
}

static int pixelTextY(const int dot = 3) {
    return (LS027_H - pixelTextHeight(dot)) / 2;
}

static void drawPixelText(const int x, const int y, const char* text, const int dot) {
    ensurePixelGlyphs();
    const int pitch = dot + LS027_PX_GAP;
    for (int i = 0; text[i] != '\0'; ++i) {
        const uint8_t ch = static_cast<uint8_t>(text[i]);
        if (ch >= 128) {
            continue;
        }
        const int gx = x + i * LS027_CLASSIC_W * pitch;
        for (int col = 0; col < 5; ++col) {
            const uint8_t bits = g_px_glyphs[ch][col];
            for (int row = 0; row < LS027_CLASSIC_H; ++row) {
                if (bits & (1u << row)) {
                    g_lcd.fillRect(gx + col * pitch, y + row * pitch, dot, dot, LS027_BLACK);
                }
            }
        }
    }
}

static void drawCenteredLabel(const int y, const uint8_t size, const char* text) {
    resetLcdText();
    g_lcd.setTextSize(size);
    const int w = static_cast<int>(strlen(text)) * LS027_CLASSIC_W * size;
    g_lcd.setCursor((LS027_W - w) / 2, y);
    g_lcd.print(text);
}

static int drawPixelTimePage(const char* title, const char* text, const char* status,
                             const char* hint, const int dot = 3) {
    const int y = pixelTextY(dot);
    g_lcd.clearDisplayBuffer();
    drawCenteredLabel(y - 40, 2, title);
    const int x = (LS027_W - pixelTextWidth(text, dot)) / 2;
    drawPixelText(x, y, text, dot);
    if (status != nullptr) {
        drawCenteredLabel(y + pixelTextHeight(dot) + 28, 2, status);
    }
    if (hint != nullptr) {
        drawCenteredLabel(LS027_H - 16, 1, hint);
    }
    resetLcdText();
    return x;
}

static uint32_t pxStopwatchElapsedMs() {
    if (g_pxsw_running) {
        return g_pxsw_accum_ms + (millis() - g_pxsw_start_ms);
    }
    return g_pxsw_accum_ms;
}

static void resetPxStopwatch() {
    g_pxsw_running = false;
    g_pxsw_accum_ms = 0;
    g_pxsw_start_ms = 0;
}

static void togglePxStopwatch() {
    if (g_pxsw_running) {
        g_pxsw_accum_ms += millis() - g_pxsw_start_ms;
        g_pxsw_running = false;
    } else {
        g_pxsw_start_ms = millis();
        g_pxsw_running = true;
    }
}

static void drawPxStopwatch() {
    const uint32_t elapsed = pxStopwatchElapsedMs();
    const unsigned long hours = elapsed / 3600000u;
    const unsigned long minutes = (elapsed / 60000u) % 60u;
    const unsigned long seconds = (elapsed / 1000u) % 60u;
    const unsigned long ms = elapsed % 1000u;
    char text[20];
    if (hours > 0) {
        snprintf(text, sizeof(text), "%lu:%02lu:%02lu.%03lu", hours, minutes, seconds, ms);
    } else {
        snprintf(text, sizeof(text), "%02lu:%02lu.%03lu", minutes, seconds, ms);
    }
    const char* status = g_pxsw_running ? "RUN" : (elapsed > 0 ? "PAUSE" : "READY");
    drawPixelTimePage("STOPWATCH", text, status, "BtnGO start/pause   x reset");
}

static uint32_t pxTimerSetupMs() {
    return (static_cast<uint32_t>(g_tm_fields[0]) * 3600u +
            static_cast<uint32_t>(g_tm_fields[1]) * 60u + static_cast<uint32_t>(g_tm_fields[2])) *
           1000u;
}

static uint32_t pxTimerRemainMs() {
    switch (g_tm_phase) {
        case PxTimerPhase::Setup:
            return pxTimerSetupMs();
        case PxTimerPhase::Running: {
            const int32_t left = static_cast<int32_t>(g_tm_end_ms - millis());
            return left > 0 ? static_cast<uint32_t>(left) : 0;
        }
        case PxTimerPhase::Paused:
            return g_tm_remain_ms;
        case PxTimerPhase::Done:
        default:
            return 0;
    }
}

static uint32_t pxTimerDisplaySec() {
    return (pxTimerRemainMs() + 999u) / 1000u;
}

static void stopPxTimerAlarm() {
    if (g_tm_beeps > 0) {
        g_tm_beeps = 0;
        releaseSpeakerQuiet();
    }
}

static void resetPxTimer() {
    stopPxTimerAlarm();
    g_tm_phase = PxTimerPhase::Setup;
    g_tm_remain_ms = 0;
}

static void togglePxTimer() {
    switch (g_tm_phase) {
        case PxTimerPhase::Setup: {
            const uint32_t total = pxTimerSetupMs();
            if (total == 0) {
                return;
            }
            g_tm_end_ms = millis() + total;
            g_tm_phase = PxTimerPhase::Running;
            break;
        }
        case PxTimerPhase::Running:
            g_tm_remain_ms = pxTimerRemainMs();
            g_tm_phase = PxTimerPhase::Paused;
            break;
        case PxTimerPhase::Paused:
            g_tm_end_ms = millis() + g_tm_remain_ms;
            g_tm_phase = PxTimerPhase::Running;
            break;
        case PxTimerPhase::Done:
            resetPxTimer();
            break;
    }
}

static void adjustPxTimer(const int delta) {
    const int limit = g_tm_field == 0 ? 100 : 60;
    g_tm_fields[g_tm_field] = (g_tm_fields[g_tm_field] + delta + limit) % limit;
}

static void drawPxTimer() {
    const uint32_t total = pxTimerDisplaySec();
    char text[12];
    snprintf(text, sizeof(text), "%02lu:%02lu:%02lu", static_cast<unsigned long>(total / 3600u),
             static_cast<unsigned long>((total / 60u) % 60u),
             static_cast<unsigned long>(total % 60u));
    const char* status = "SET";
    const char* hint = "BtnGO start   ,/ field   ;. adjust";
    if (g_tm_phase == PxTimerPhase::Running) {
        status = "RUN";
        hint = "BtnGO pause   x reset";
    } else if (g_tm_phase == PxTimerPhase::Paused) {
        status = "PAUSE";
        hint = "BtnGO resume   x reset";
    } else if (g_tm_phase == PxTimerPhase::Done) {
        status = "DONE";
        hint = "BtnGO / x reset";
    }
    const int x = drawPixelTimePage("TIMER", text, status, hint);
    if (g_tm_phase == PxTimerPhase::Setup) {
        const int fx = x + g_tm_field * 3 * LS027_CLASSIC_W * (3 + LS027_PX_GAP);
        g_lcd.fillRect(fx, pixelTextY() + pixelTextHeight() + 6, pixelTextWidth("00"), 3,
                       LS027_BLACK);
    }
    g_tm_drawn_sec = total;
}

// 返回 true 表示倒计时刚结束
static bool pollPxTimer() {
    const uint32_t now = millis();
    bool expired = false;
    if (g_tm_phase == PxTimerPhase::Running && pxTimerRemainMs() == 0) {
        g_tm_phase = PxTimerPhase::Done;
        g_tm_remain_ms = 0;
        g_tm_beeps = 4; // 3 声 + 收尾静音
        g_tm_next_beep_ms = now;
        expired = true;
    }
    if (g_tm_beeps > 0 && static_cast<int32_t>(now - g_tm_next_beep_ms) >= 0) {
        if (g_tm_beeps == 1) {
            stopPxTimerAlarm();
        } else {
            playUiTone(1200.0f, 150);
            --g_tm_beeps;
            g_tm_next_beep_ms = now + 300;
        }
    }
    return expired;
}

static void drawPxClock() {
    const int dot = g_clock_dot;
    struct tm timeinfo{};
    const char* source = "none";
    char text[16];
    if (readLs027Time(timeinfo, source)) {
        snprintf(text, sizeof(text), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min,
                 timeinfo.tm_sec);
        g_clock_sec = timeinfo.tm_sec;
        char date[24];
        snprintf(date, sizeof(date), "%04d-%02d-%02d", timeinfo.tm_year + 1900,
                 timeinfo.tm_mon + 1, timeinfo.tm_mday);
        drawPixelTimePage("TIME", text, date, nullptr, dot);
    } else {
        g_clock_sec = -2;
        drawPixelTimePage("TIME", "--:--:--", "NO TIME", "set time in Time app", dot);
    }
}

static void applyPattern() {
    resetLcdText();
    g_cleared = false;
    switch (g_pattern) {
        case Ls027Pattern::PxStopwatch:
            drawPxStopwatch();
            break;
        case Ls027Pattern::PxTimer:
            drawPxTimer();
            break;
        case Ls027Pattern::PxClock:
            drawPxClock();
            break;
        case Ls027Pattern::Test:
            drawTestPage();
            break;
        case Ls027Pattern::Fonts:
        default:
            drawFontPage();
            break;
    }
}

static void toggleLs027Vcom() {
    g_vcom = g_vcom ? 0x00 : LS027_VCOM_BIT;
}

static void beginLs027Txn() {
    ensureLs027Spi();
    pinMode(LS027_CS, OUTPUT);
    g_ls027_spi.beginTransaction(SPISettings(LS027_SPI_HZ, LSBFIRST, SPI_MODE0));
    digitalWrite(LS027_CS, HIGH);
}

static void endLs027Txn() {
    digitalWrite(LS027_CS, LOW);
    g_ls027_spi.endTransaction();
    idleChipSelect();
}

static bool ensureSentBuf() {
    if (g_sent_buf != nullptr) {
        return true;
    }
    g_sent_buf = static_cast<uint8_t*>(malloc(LS027_BUF_BYTES));
    g_sent_valid = false;
    return g_sent_buf != nullptr;
}

static bool panelInverted() {
    return g_pattern == Ls027Pattern::Test && g_test_invert && !g_cleared;
}

static void sendLs027Line(const uint8_t* buf, const int y) {
    uint8_t line[LS027_BPL + 2];
    line[0] = static_cast<uint8_t>(y + 1);
    memcpy(line + 1, buf + y * LS027_BPL, LS027_BPL);
    if (panelInverted()) {
        for (int i = 1; i <= LS027_BPL; ++i) {
            line[i] = static_cast<uint8_t>(~line[i]);
        }
    }
    line[LS027_BPL + 1] = 0x00;
    // ESP32 transfer(buf, n) 会覆盖发送缓冲，每行单独填
    g_ls027_spi.transfer(line, sizeof(line));
}

// 只把相对上次已发送内容有变化的行写到 Memory LCD；像素未变则只带一行完成 VCOM
static void refreshPanel() {
    if (!g_ok) {
        return;
    }
    uint8_t* buf = g_lcd.getBuffer();
    if (buf == nullptr) {
        return;
    }
    const bool have_shadow = ensureSentBuf();
    if (panelInverted() != g_sent_inverted) {
        g_sent_valid = false;
        g_sent_inverted = panelInverted();
    }
    beginLs027Txn();
    g_ls027_spi.transfer(static_cast<uint8_t>(g_vcom | LS027_WRITECMD));
    toggleLs027Vcom();

    int sent_lines = 0;
    for (int y = 0; y < LS027_H; ++y) {
        const uint8_t* src = buf + y * LS027_BPL;
        if (have_shadow && g_sent_valid &&
            memcmp(src, g_sent_buf + y * LS027_BPL, LS027_BPL) == 0) {
            continue;
        }
        sendLs027Line(buf, y);
        if (have_shadow) {
            memcpy(g_sent_buf + y * LS027_BPL, src, LS027_BPL);
        }
        ++sent_lines;
    }
    if (sent_lines == 0) {
        // 静止画面仍须翻转 VCOM；沿用写模式重发一行，协议与全量 refresh 一致
        sendLs027Line(buf, 0);
    }
    g_ls027_spi.transfer(static_cast<uint8_t>(0x00));
    endLs027Txn();
    if (have_shadow) {
        g_sent_valid = true;
    }
    ++g_refresh_count;
    g_last_vcom_ms = millis();
}

static void clearPanelWhite() {
    uint8_t* buf = g_lcd.getBuffer();
    if (buf != nullptr) {
        memset(buf, 0xFF, LS027_BUF_BYTES);
    }
    beginLs027Txn();
    uint8_t clear_data[2] = {static_cast<uint8_t>(g_vcom | LS027_CLEAR_BIT), 0x00};
    g_ls027_spi.transfer(clear_data, 2);
    toggleLs027Vcom();
    endLs027Txn();
    g_sent_inverted = false;
    if (ensureSentBuf()) {
        memset(g_sent_buf, 0xFF, LS027_BUF_BYTES);
        g_sent_valid = true;
    }
}

static bool beginPanel() {
    ensureLs027Spi();
    if (!g_begun) {
        if (!g_lcd.begin()) {
            g_ok = false;
            setLs027Status("no 12KB buf");
            return false;
        }
        g_begun = true;
        // BusIO 可能把硬件 SPI 脚改回默认，重新绑定 EXT14
        ensureLs027Spi();
    }
    g_ok = true;
    setDispPin(true);
    applyPattern();
    refreshPanel();
    setLs027Status("panel on");
    return true;
}

static void fillHelpLines(AppHelpLine* lines) {
    int n = 0;
    lines[n++] = appHelpTextColored("Need Cardputer-ADV EXT14", APP_COLOR_WARN);
    lines[n++] = appHelpText("Sharp LS027B7DH01A 400x240");
    lines[n++] = appHelpText("Face up, cable down: L=10 R=1");
    lines[n++] = appHelpText("VDD/VDDA = #6 5VOUT");
    lines[n++] = appHelpLabelText("SCS", APP_COLOR_LABEL, " G5 EXT #13, active HIGH");
    lines[n++] = appHelpLabelText("DISP", APP_COLOR_LABEL, " G6 EXT #5, drive HIGH");
    lines[n++] = appHelpKey('t', "test patterns and animations");
    lines[n++] = appHelpText("test: ;. switch, i invert");
    lines[n++] = appHelpKey('f', "Adafruit GFX library fonts");
    lines[n++] = appHelpText("[] / arrows: change font");
    lines[n++] = appHelpKey('q', "dot-matrix stopwatch with ms");
    lines[n++] = appHelpKey('e', "dot-matrix countdown timer");
    lines[n++] = appHelpKey('k', "dot-matrix current time");
    lines[n++] = appHelpText("clock: - = change time size");
    lines[n++] = appHelpKey('x', "reset stopwatch / timer");
    lines[n++] = appHelpText("timer: ,/ field, ;. adjust");
    lines[n++] = appHelpBadge("BtnGO", "stopwatch / timer run");
    lines[n++] = appHelpKey('r', "redraw / re-init panel");
    lines[n++] = appHelpKey('w', "pin map");
    lines[n++] = appHelpKey('c', "clear to white");
    lines[n++] = appHelpKey('i', "invert framebuffer");
    lines[n++] = appHelpKey('o', "DISP on / off");
    lines[n++] = appHelpText("Idle 10s: LCD off; any key wakes");
    lines[n++] = appHelpText("SPI 2 MHz, LSB first, Mode 0");
    lines[n++] = appHelpText("No backlight; use ambient light");
    (void)n;
}

static void drawLs027Help() {
    AppHelpLine lines[LS027_HELP_LINES];
    fillHelpLines(lines);
    drawAppHelpLines("LS027", lines, LS027_HELP_LINES, g_help_page);
}

static int liveRowY(const int row) {
    return APP_CONTENT_INSET_Y + row * INFO_LINE_H;
}

static void formatVcomCount(char* out, const size_t out_len) {
    snprintf(out, out_len, "%u", static_cast<unsigned>(g_refresh_count));
}

static void drawLiveRow(const int row, const char* label, const char* value) {
    const int x = APP_CONTENT_X;
    const int y = liveRowY(row);
    const int w = M5Cardputer.Display.width() - x;
    M5Cardputer.Display.fillRect(x, y, w, INFO_LINE_H, BLACK);
    drawInfoLineAt(x, y, label, value);
}

static void snapshotLivePage() {
    g_live_drawn = true;
    g_drawn_disp_on = g_disp_on;
    g_drawn_pattern = g_pattern;
    g_drawn_refresh_count = g_refresh_count;
    strncpy(g_drawn_status, g_status_msg, sizeof(g_drawn_status) - 1);
    g_drawn_status[sizeof(g_drawn_status) - 1] = '\0';
}

static void drawLivePage() {
    beginAppScreen("LS027");
    int y = APP_CONTENT_INSET_Y;
    const int x = APP_CONTENT_X;

    drawInfoLine(x, y, "Panel", g_ok ? "400x240 MEM" : "NO BUFFER");
    drawInfoLine(x, y, "SPI", "2MHz LSB G40/G14");
    drawInfoLine(x, y, "CS", "G5  DISP G6");
    drawInfoLine(x, y, "DISP", g_disp_on ? "ON" : "OFF");
    drawInfoLine(x, y, "Pat", patternName(g_pattern));

    char vcom_buf[16];
    formatVcomCount(vcom_buf, sizeof(vcom_buf));
    drawInfoLine(x, y, "VCOM", vcom_buf);
    drawInfoLine(x, y, "Stat", g_status_msg);
    snapshotLivePage();
}

// VCOM 计数刷新时只重画变化行，避免 beginAppScreen 整屏清闪
static void refreshLivePage() {
    if (g_display_blanked || g_help_visible || g_view != Ls027View::Live) {
        return;
    }
    if (!g_live_drawn) {
        drawLivePage();
        return;
    }
    if (g_disp_on != g_drawn_disp_on) {
        drawLiveRow(LIVE_ROW_DISP, "DISP", g_disp_on ? "ON" : "OFF");
        g_drawn_disp_on = g_disp_on;
    }
    if (g_pattern != g_drawn_pattern) {
        drawLiveRow(LIVE_ROW_PAT, "Pat", patternName(g_pattern));
        g_drawn_pattern = g_pattern;
    }
    if (g_refresh_count != g_drawn_refresh_count) {
        char vcom_buf[16];
        formatVcomCount(vcom_buf, sizeof(vcom_buf));
        drawLiveRow(LIVE_ROW_VCOM, "VCOM", vcom_buf);
        g_drawn_refresh_count = g_refresh_count;
    }
    if (strcmp(g_status_msg, g_drawn_status) != 0) {
        drawLiveRow(LIVE_ROW_STAT, "Stat", g_status_msg);
        strncpy(g_drawn_status, g_status_msg, sizeof(g_drawn_status) - 1);
        g_drawn_status[sizeof(g_drawn_status) - 1] = '\0';
    }
}

static void drawWirePage() {
    beginAppScreen("LS027");
    auto& d = M5Cardputer.Display;
    int y = APP_CONTENT_INSET_Y;
    const int x = APP_CONTENT_X;
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_HINT, BLACK);

    const char* rows[] = {
        "Face up cable down: L10 R1",
        "SCLK  G40  EXT #7",
        "SI    G14  EXT #9",
        "SCS   G5   EXT #13",
        "DISP  G6   EXT #5",
        "VDD   5V   EXT #6",
        "GND/EXTMODE/COMIN #4",
    };
    for (const char* row : rows) {
        d.setCursor(x, y);
        d.print(row);
        y += 12;
    }
    d.setTextColor(APP_COLOR_WARN, BLACK);
    d.setCursor(x, y + 2);
    d.print("Do not put 5V on SPI pins");
}

static void drawLs027Screen() {
    g_live_drawn = false;
    if (g_view == Ls027View::Wire) {
        drawWirePage();
    } else {
        drawLivePage();
    }
}

static void noteLs027Activity() {
    g_last_input_ms = millis();
}

// 只关自带屏，外接 LS027 继续刷新
static void blankHostDisplay() {
    if (g_display_blanked) {
        return;
    }
    g_saved_brightness = M5Cardputer.Display.getBrightness();
    if (g_saved_brightness == 0) {
        g_saved_brightness = 30;
    }
    M5Cardputer.Display.sleep();
    M5Cardputer.Display.waitDisplay();
    M5Cardputer.Display.setBrightness(0);
    g_display_blanked = true;
}

static void wakeHostDisplay(const bool redraw) {
    if (!g_display_blanked) {
        return;
    }
    M5Cardputer.Display.wakeup();
    M5Cardputer.Display.setBrightness(g_saved_brightness);
    g_display_blanked = false;
    noteLs027Activity();
    if (redraw) {
        drawLs027Screen();
    }
}

// 有输入时重置计时并亮屏；按键功能照常执行，外接屏上的操作不用按两次
static void pollHostDisplay() {
    // 勿调用 Keyboard.isChange()，会吞掉主循环的按键边沿
    if (M5Cardputer.Keyboard.isPressed() || M5Cardputer.BtnA.isPressed()) {
        noteLs027Activity();
        wakeHostDisplay(true);
        return;
    }
    if (g_help_visible || g_view != Ls027View::Live) {
        noteLs027Activity();
        return;
    }
    if (millis() - g_last_input_ms >= LS027_BLANK_IDLE_MS) {
        blankHostDisplay();
    }
}

static void cyclePattern(const Ls027Pattern pattern) {
    g_pattern = pattern;
    if (g_ok) {
        applyPattern();
        refreshPanel();
        g_last_clock_ms = millis();
        g_last_anim_ms = millis();
        if (pattern == Ls027Pattern::Test) {
            setTestStatus();
        } else {
            setLs027Status(patternName(pattern));
        }
    }
    drawLs027Screen();
}

static int getDemoNavDelta(const Keyboard_Class::KeysState& status) {
    const int help_delta = getHelpNavDelta(status);
    if (help_delta != 0) {
        return help_delta;
    }
    for (const char raw : status.word) {
        const char c = lowerKey(raw);
        if (c == ',' || c == ';') {
            return -1;
        }
        if (c == '/' || c == '.') {
            return 1;
        }
    }
    return 0;
}

} // namespace

void enterLs027App() {
    leaveLs027App();
    g_app_open = true;
    g_help_visible = false;
    g_help_page = 0;
    g_view = Ls027View::Live;
    g_pattern = Ls027Pattern::Fonts;
    g_test = Ls027Test::Grid;
    g_test_invert = false;
    g_refresh_count = 0;
    setLs027Status("init...");
    if (!beginPanel()) {
        g_view = Ls027View::Wire;
    }
    noteLs027Activity();
    drawLs027Screen();
}

void leaveLs027App() {
    wakeHostDisplay(false);
    g_help_visible = false;
    g_app_open = false;
    resetPxStopwatch();
    resetPxTimer();
    setDispPin(false);
    idleChipSelect();
}

void updateLs027App() {
    if (!g_ok || !g_app_open) {
        return;
    }
    pollHostDisplay();
    const uint32_t now = millis();
    const bool timer_expired = pollPxTimer();
    if (!g_cleared) {
        if (isTestAnim()) {
            if (now - g_last_anim_ms >= LS027_ANIM_MS) {
                if (g_test == Ls027Test::Snow) {
                    stepSnow();
                    drawSnowFrame();
                } else {
                    stepFireworks();
                    drawFireworksFrame();
                }
                refreshPanel();
                g_last_anim_ms = now;
                refreshLivePage();
            }
            return;
        }
        if (g_pattern == Ls027Pattern::PxStopwatch) {
            if (!g_help_visible && M5Cardputer.BtnA.wasPressed()) {
                togglePxStopwatch();
                drawPxStopwatch();
                refreshPanel();
                refreshLivePage();
            }
            if (g_pxsw_running) {
                drawPxStopwatch();
                refreshPanel();
                if (now - g_last_clock_ms >= 1000) {
                    g_last_clock_ms = now;
                    refreshLivePage();
                }
                return;
            }
        } else if (g_pattern == Ls027Pattern::PxTimer) {
            bool redraw = timer_expired;
            if (!g_help_visible && M5Cardputer.BtnA.wasPressed()) {
                togglePxTimer();
                redraw = true;
            } else if (g_tm_phase == PxTimerPhase::Running &&
                       pxTimerDisplaySec() != g_tm_drawn_sec) {
                redraw = true;
            }
            if (redraw) {
                drawPxTimer();
                refreshPanel();
                refreshLivePage();
                return;
            }
        } else if (g_pattern == Ls027Pattern::PxClock &&
                   now - g_last_clock_ms >= LS027_CLOCK_MS) {
            struct tm timeinfo{};
            const char* source = "none";
            const bool ok = readLs027Time(timeinfo, source);
            const int sec = ok ? timeinfo.tm_sec : -2;
            g_last_clock_ms = now;
            if (sec != g_clock_sec) {
                drawPxClock();
                refreshPanel();
                refreshLivePage();
                return;
            }
        }
    }
    if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
        refreshPanel();
        refreshLivePage();
    }
}

void pollLs027Vcom() {
    if (!g_ok || g_app_open) {
        return;
    }
    // CC1101 占用同一组 SPI，空闲翻转会打断收发
    if (isExI2cCc1101Active()) {
        return;
    }
    const uint32_t now = millis();
    if (now - g_last_vcom_ms >= LS027_VCOM_MS * 2) {
        refreshPanel();
    }
}

void handleLs027App(const Keyboard_Class::KeysState& status) {
    noteLs027Activity();
    wakeHostDisplay(true);
    if (g_help_visible) {
        for (const char raw : status.word) {
            if (lowerKey(raw) == 'h') {
                g_help_visible = false;
                drawLs027Screen();
                return;
            }
        }
        const int delta = getHelpNavDelta(status);
        if (delta != 0) {
            g_help_page =
                applyHelpPageDelta(g_help_page, appHelpPageCount(LS027_HELP_LINES), delta);
            drawLs027Help();
        }
        return;
    }

    for (const char raw : status.word) {
        const char c = lowerKey(raw);
        if (c == 'h') {
            g_help_visible = true;
            g_help_page = 0;
            drawLs027Help();
            return;
        }
        if (c == 'w') {
            g_view = Ls027View::Wire;
            drawLs027Screen();
            return;
        }
        if (c == 'r') {
            beginPanel();
            g_view = Ls027View::Live;
            drawLs027Screen();
            return;
        }
        if (c == 't') {
            cyclePattern(Ls027Pattern::Test);
            return;
        }
        if (c == 'f') {
            cyclePattern(Ls027Pattern::Fonts);
            return;
        }
        if (c == 'q') {
            cyclePattern(Ls027Pattern::PxStopwatch);
            return;
        }
        if (c == 'e') {
            cyclePattern(Ls027Pattern::PxTimer);
            return;
        }
        if (c == 'k') {
            cyclePattern(Ls027Pattern::PxClock);
            return;
        }
        if (g_ok && g_pattern == Ls027Pattern::PxClock &&
            (c == '-' || c == '_' || c == '=' || c == '+')) {
            const int step = (c == '=' || c == '+') ? 1 : -1;
            g_clock_dot = constrain(g_clock_dot + step, LS027_CLOCK_DOT_MIN, LS027_CLOCK_DOT_MAX);
            g_cleared = false;
            drawPxClock();
            refreshPanel();
            char msg[16];
            snprintf(msg, sizeof(msg), "clock %dx", g_clock_dot);
            setLs027Status(msg);
            refreshLivePage();
            return;
        }
        if (c == 'x' && g_ok) {
            if (g_pattern == Ls027Pattern::PxStopwatch) {
                resetPxStopwatch();
                drawPxStopwatch();
            } else if (g_pattern == Ls027Pattern::PxTimer) {
                resetPxTimer();
                drawPxTimer();
            } else {
                continue;
            }
            g_cleared = false;
            refreshPanel();
            setLs027Status("reset");
            drawLs027Screen();
            return;
        }
        if (c == 'c') {
            if (g_ok) {
                g_cleared = true;
                clearPanelWhite();
                ++g_refresh_count;
                g_last_vcom_ms = millis();
                setLs027Status("cleared");
            }
            drawLs027Screen();
            return;
        }
        if (c == 'i' && g_ok && g_pattern == Ls027Pattern::Test) {
            g_test_invert = !g_test_invert;
            if (g_cleared) {
                g_cleared = false;
                drawTestPage();
            }
            refreshPanel();
            setTestStatus();
            refreshLivePage();
            return;
        }
        if (c == 'i') {
            if (g_ok && g_lcd.getBuffer() != nullptr) {
                uint8_t* buf = g_lcd.getBuffer();
                const int nbytes = (LS027_W * LS027_H) / 8;
                for (int i = 0; i < nbytes; ++i) {
                    buf[i] = static_cast<uint8_t>(~buf[i]);
                }
                refreshPanel();
                setLs027Status("inverted");
            }
            drawLs027Screen();
            return;
        }
        if (c == 'o') {
            setDispPin(!g_disp_on);
            setLs027Status(g_disp_on ? "DISP on" : "DISP off");
            drawLs027Screen();
            return;
        }
    }

    if (g_pattern == Ls027Pattern::PxTimer) {
        if (!g_ok || g_tm_phase != PxTimerPhase::Setup) {
            return;
        }
        int field_delta = getBracketNavDelta(status);
        int value_delta = 0;
        for (const uint8_t hid : status.hid_keys) {
            if (hid == 0x50 || hid == 0x36) {
                field_delta = -1;
            } else if (hid == 0x4F || hid == 0x38) {
                field_delta = 1;
            } else if (hid == 0x52 || hid == 0x33) {
                value_delta = 1;
            } else if (hid == 0x51 || hid == 0x37) {
                value_delta = -1;
            }
        }
        for (const char c : status.word) {
            if (c == ',') {
                field_delta = -1;
            } else if (c == '/') {
                field_delta = 1;
            } else if (c == ';') {
                value_delta = 1;
            } else if (c == '.') {
                value_delta = -1;
            }
        }
        if (field_delta == 0 && value_delta == 0) {
            return;
        }
        g_tm_field = (g_tm_field + field_delta + 3) % 3;
        if (value_delta != 0) {
            adjustPxTimer(value_delta);
        }
        g_cleared = false;
        drawPxTimer();
        refreshPanel();
        refreshLivePage();
        return;
    }

    if (g_pattern == Ls027Pattern::Test) {
        int step = 0;
        for (const uint8_t hid : status.hid_keys) {
            if (hid == 0x52 || hid == 0x33) {
                step = -1;
            } else if (hid == 0x51 || hid == 0x37) {
                step = 1;
            }
        }
        for (const char c : status.word) {
            if (c == ';') {
                step = -1;
            } else if (c == '.') {
                step = 1;
            }
        }
        if (step != 0 && g_ok) {
            const int count = static_cast<int>(Ls027Test::Count);
            g_test = static_cast<Ls027Test>((static_cast<int>(g_test) + step + count) % count);
            g_cleared = false;
            drawTestPage();
            refreshPanel();
            g_last_anim_ms = millis();
            setTestStatus();
            refreshLivePage();
        }
        return;
    }

    const int delta = getDemoNavDelta(status);
    if (delta == 0 || !g_ok) {
        return;
    }
    if (g_pattern == Ls027Pattern::Fonts) {
        const int font_count = ls027GfxFontCount();
        g_font_index = (g_font_index + delta + font_count) % font_count;
        g_cleared = false;
        drawFontPage();
        refreshPanel();
        setLs027Status(ls027GfxFontName(g_font_index));
        drawLs027Screen();
    }
}

bool closeLs027Help() {
    if (!g_help_visible) {
        return false;
    }
    noteLs027Activity();
    g_help_visible = false;
    drawLs027Screen();
    return true;
}

bool isLs027HelpVisible() {
    return g_help_visible;
}

bool handleLs027Back() {
    if (g_help_visible) {
        return closeLs027Help();
    }
    if (g_view == Ls027View::Wire) {
        noteLs027Activity();
        g_view = Ls027View::Live;
        drawLs027Screen();
        return true;
    }
    return false;
}

bool isLs027DisplayBlanked() {
    return g_display_blanked;
}

bool isLs027StopwatchActive() {
    return g_app_open && g_ok && !g_cleared && g_pattern == Ls027Pattern::PxStopwatch &&
           g_pxsw_running && !g_help_visible;
}

void getLs027ShotFeature(char* out, const size_t out_len) {
    if (out == nullptr || out_len == 0) {
        return;
    }
    const char* feature = "fonts";
    if (g_help_visible) {
        feature = "help";
    } else if (g_view == Ls027View::Wire) {
        feature = "wire";
    } else if (g_pattern == Ls027Pattern::PxStopwatch) {
        feature = "px-stopwatch";
    } else if (g_pattern == Ls027Pattern::PxTimer) {
        feature = "px-timer";
    } else if (g_pattern == Ls027Pattern::PxClock) {
        feature = "px-clock";
    } else if (g_pattern == Ls027Pattern::Test) {
        feature = "test";
    }
    strncpy(out, feature, out_len - 1);
    out[out_len - 1] = '\0';
}
