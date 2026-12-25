#include "app_ls027.h"
#include "app_common.h"
#include "app_config.h"
#include "app_device_icons.h"
#include "app_ex_i2c.h"
#include "app_header.h"
#include <Adafruit_SharpMem.h>
#include <SPI.h>
#include <cmath>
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
static constexpr uint32_t LS027_ANIM_MS = 45;
static constexpr uint32_t LS027_CLOCK_MS = 200;
static constexpr int LS027_HELP_LINES = 35;
static constexpr int LS027_CLASSIC_W = 6; // Adafruit 默认字体步进
static constexpr int LS027_CLASSIC_H = 8;
static constexpr int LS027_BLACK = 0;
static constexpr int LS027_WHITE = 1;
static constexpr int LS027_BPL = LS027_W / 8;
static constexpr int LS027_BUF_BYTES = (LS027_W * LS027_H) / 8;
static constexpr uint8_t LS027_WRITECMD = 0x01; // 与 Adafruit SharpMem 相同，LSB first
static constexpr uint8_t LS027_VCOM_BIT = 0x02;
static constexpr uint8_t LS027_CLEAR_BIT = 0x04;
static constexpr int SNOW_COUNT = 72;
static constexpr int SPARK_COUNT = 48;
static constexpr int BURST_SPARKS = 16;
static constexpr int LIVE_ROW_DISP = 3;
static constexpr int LIVE_ROW_PAT = 4;
static constexpr int LIVE_ROW_VCOM = 5;
static constexpr int LIVE_ROW_STAT = 6;

enum class Ls027View : uint8_t {
    Live = 0,
    Wire,
};

enum class Ls027Pattern : uint8_t {
    Grid = 0,
    Check1,
    Check2,
    Check4,
    SolidBlack,
    SolidSplit,
    Snow,
    Fireworks,
    Bars,
    Fonts,
    Clock,
    ClockLarge,
    ClockSmall,
    ClockFull,
    ClockHuge,
    Stopwatch,
    Calendar,
    Mijia,
    Count,
};

static const char* LS027_CAL_WD[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
static const char* LS027_CAL_MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char* LS027_MIJIA_CATALOG[] = {
    "light",    "lamp2",   "bslamp2", "fan",         "plug",        "sensor_ht",
    "airpurifier", "camera", "cooker", "fryer",      "juicer",      "wifispeaker",
    "default",  nullptr,
};
static constexpr int LS027_MIJIA_COLS = 5;
static constexpr int LS027_MIJIA_ROWS = 2;
static constexpr int LS027_MIJIA_PAGE = LS027_MIJIA_COLS * LS027_MIJIA_ROWS;

static const char* LS027_WDAY[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                  "Thursday", "Friday", "Saturday"};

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
static int g_help_page = 0;
static Ls027View g_view = Ls027View::Live;
static Ls027Pattern g_pattern = Ls027Pattern::Grid;
static uint16_t g_refresh_count = 0;
static uint32_t g_last_vcom_ms = 0;
static uint32_t g_last_anim_ms = 0;
static char g_status_msg[32] = "not init";
static uint8_t g_vcom = LS027_VCOM_BIT;
static uint8_t* g_sent_buf = nullptr;
static bool g_sent_valid = false;
static bool g_live_drawn = false;
static bool g_drawn_disp_on = false;
static Ls027Pattern g_drawn_pattern = Ls027Pattern::Grid;
static uint16_t g_drawn_refresh_count = 0;
static char g_drawn_status[32] = "";
static SnowFlake g_snow[SNOW_COUNT];
static Spark g_sparks[SPARK_COUNT];
static uint8_t g_firework_cooldown = 0;
static M5Canvas g_canvas(&M5Cardputer.Display);
static bool g_canvas_ok = false;
static int g_font_index = 0;
static int g_clock_sec = -1;
static uint32_t g_last_clock_ms = 0;
static bool g_sw_running = false;
static uint32_t g_sw_accum_ms = 0;
static uint32_t g_sw_start_ms = 0;
static uint32_t g_sw_fps_window_ms = 0;
static uint16_t g_sw_frames = 0;
static uint16_t g_sw_fps = 0;
static uint16_t g_sw_frame_ms = 0;
static bool g_sw_page_ready = false;
static bool g_sw_drawn_running = false;
static uint16_t g_sw_drawn_fps = 0xFFFF;
static uint16_t g_sw_drawn_frame_ms = 0xFFFF;
static int g_cal_year = 2026;
static int g_cal_month = 1;
static int g_cal_today_y = -1;
static int g_cal_today_m = -1;
static int g_cal_today_d = -1;
static bool g_cal_has_today = false;
static int g_mijia_page = 0;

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

static bool isAnimPattern(const Ls027Pattern pattern) {
    return pattern == Ls027Pattern::Snow || pattern == Ls027Pattern::Fireworks;
}

static bool isClockPattern(const Ls027Pattern pattern) {
    return pattern == Ls027Pattern::Clock || pattern == Ls027Pattern::ClockLarge ||
           pattern == Ls027Pattern::ClockSmall || pattern == Ls027Pattern::ClockFull ||
           pattern == Ls027Pattern::ClockHuge;
}

static void resetLcdText() {
    ls027GfxResetText(g_lcd);
}

static const char* patternName(const Ls027Pattern pattern) {
    switch (pattern) {
        case Ls027Pattern::Check1:
            return "1x1";
        case Ls027Pattern::Check2:
            return "2x2";
        case Ls027Pattern::Check4:
            return "4x4";
        case Ls027Pattern::SolidBlack:
            return "BLACK";
        case Ls027Pattern::SolidSplit:
            return "SPLIT";
        case Ls027Pattern::Snow:
            return "SNOW";
        case Ls027Pattern::Fireworks:
            return "FIREWORK";
        case Ls027Pattern::Bars:
            return "BARS";
        case Ls027Pattern::Fonts:
            return "FONTS";
        case Ls027Pattern::Clock:
            return "CLOCK";
        case Ls027Pattern::ClockLarge:
            return "BIGCLK";
        case Ls027Pattern::ClockSmall:
            return "SMLCLK";
        case Ls027Pattern::ClockFull:
            return "FULLCLK";
        case Ls027Pattern::ClockHuge:
            return "MAXCLK";
        case Ls027Pattern::Stopwatch:
            return "SWATCH";
        case Ls027Pattern::Calendar:
            return "CAL";
        case Ls027Pattern::Mijia:
            return "MIJIA";
        case Ls027Pattern::Grid:
        default:
            return "GRID";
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

static bool ensureCanvas() {
    if (g_canvas_ok) {
        return true;
    }
    g_canvas.setColorDepth(1);
    g_canvas_ok = g_canvas.createSprite(LS027_W, LS027_H);
    return g_canvas_ok;
}

static void releaseCanvas() {
    if (!g_canvas_ok) {
        return;
    }
    g_canvas.deleteSprite();
    g_canvas_ok = false;
}

static void applyCanvasFont(const lgfx::IFont* font, const uint8_t text_size) {
    if (font != nullptr) {
        g_canvas.setFont(font);
        g_canvas.setTextSize(1);
    } else {
        g_canvas.setFont(&fonts::Font0);
        g_canvas.setTextSize(text_size);
    }
    g_canvas.setTextDatum(textdatum_t::top_left);
    g_canvas.setTextWrap(false, false);
    g_canvas.setTextColor(TFT_BLACK, TFT_WHITE);
}

static void blitCanvasToLcd() {
    uint8_t* buf = g_lcd.getBuffer();
    if (buf == nullptr) {
        return;
    }
    memset(buf, 0xFF, LS027_BUF_BYTES);
    for (int y = 0; y < LS027_H; ++y) {
        for (int x = 0; x < LS027_W; ++x) {
            if (g_canvas.readPixel(x, y) == 0) {
                // Adafruit SharpMem：每字节 LSB 是该组最左像素
                buf[(y * LS027_W + x) / 8] &= static_cast<uint8_t>(~(1u << (x & 7)));
            }
        }
    }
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

static void drawHand(const int cx, const int cy, const float turns, const int len) {
    const float rad = (turns * 6.2831853f) - 1.5707963f;
    const int x = cx + static_cast<int>(std::lround(std::cos(rad) * static_cast<float>(len)));
    const int y = cy + static_cast<int>(std::lround(std::sin(rad) * static_cast<float>(len)));
    g_lcd.drawLine(cx, cy, x, y, LS027_BLACK);
}

static void drawFontPage() {
    g_lcd.clearDisplayBuffer();
    ls027GfxDrawFontPage(g_lcd, g_font_index, LS027_W, LS027_H);
}

static void drawAnalogClock() {
    g_lcd.clearDisplayBuffer();
    struct tm timeinfo{};
    const char* source = "none";
    const bool ok = readLs027Time(timeinfo, source);
    const int cx = LS027_W / 2;
    const int cy = LS027_H / 2;
    const int radius = 108;
    g_lcd.drawCircle(cx, cy, radius, LS027_BLACK);
    g_lcd.drawCircle(cx, cy, radius - 1, LS027_BLACK);
    for (int i = 0; i < 60; ++i) {
        const float rad = (static_cast<float>(i) / 60.0f) * 6.2831853f - 1.5707963f;
        const int outer = radius - 4;
        const int inner = (i % 5 == 0) ? radius - 16 : radius - 10;
        const int x0 = cx + static_cast<int>(std::lround(std::cos(rad) * static_cast<float>(inner)));
        const int y0 = cy + static_cast<int>(std::lround(std::sin(rad) * static_cast<float>(inner)));
        const int x1 = cx + static_cast<int>(std::lround(std::cos(rad) * static_cast<float>(outer)));
        const int y1 = cy + static_cast<int>(std::lround(std::sin(rad) * static_cast<float>(outer)));
        g_lcd.drawLine(x0, y0, x1, y1, LS027_BLACK);
    }
    if (!ok) {
        g_lcd.setTextColor(LS027_BLACK);
        g_lcd.setTextSize(2);
        g_lcd.setCursor(cx - 48, cy - 8);
        g_lcd.print("NO TIME");
        g_clock_sec = -2;
        return;
    }
    const float sec = static_cast<float>(timeinfo.tm_sec) / 60.0f;
    const float minute = (static_cast<float>(timeinfo.tm_min) + sec) / 60.0f;
    const float hour =
        (static_cast<float>(timeinfo.tm_hour % 12) + static_cast<float>(timeinfo.tm_min) / 60.0f) /
        12.0f;
    drawHand(cx, cy, hour, 52);
    drawHand(cx, cy, hour, 51);
    drawHand(cx, cy, minute, 74);
    drawHand(cx, cy, sec, 90);
    g_lcd.fillCircle(cx, cy, 3, LS027_BLACK);
    g_clock_sec = timeinfo.tm_sec;
}

static void drawDigitalClock(const bool large) {
    struct tm timeinfo{};
    const char* source = "none";
    const bool ok = readLs027Time(timeinfo, source);
    char text[16];
    if (ok) {
        snprintf(text, sizeof(text), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min,
                 timeinfo.tm_sec);
        g_clock_sec = timeinfo.tm_sec;
    } else {
        strncpy(text, "--:--:--", sizeof(text) - 1);
        text[sizeof(text) - 1] = '\0';
    }

    if (!ensureCanvas()) {
        g_lcd.clearDisplayBuffer();
        g_lcd.setTextColor(LS027_BLACK);
        g_lcd.setTextSize(large ? 4 : 2);
        g_lcd.setCursor(large ? 40 : 120, large ? 96 : 108);
        g_lcd.print(text);
        return;
    }

    g_canvas.fillScreen(TFT_WHITE);
    if (large) {
        applyCanvasFont(&fonts::Font7, 1);
        const int tw = g_canvas.textWidth(text);
        const int th = g_canvas.fontHeight();
        g_canvas.setCursor((LS027_W - tw) / 2, (LS027_H - th) / 2);
        g_canvas.print(text);
    } else {
        applyCanvasFont(&fonts::TomThumb, 1);
        g_canvas.setCursor(8, 8);
        g_canvas.print(text);
        applyCanvasFont(&fonts::Font0, 1);
        g_canvas.setCursor(8, 24);
        g_canvas.print(ok ? source : "set time in Time app");
    }
    blitCanvasToLcd();
}

static void drawHugeClock() {
    struct tm timeinfo{};
    const char* source = "none";
    const bool ok = readLs027Time(timeinfo, source);
    char text[16];
    if (ok) {
        snprintf(text, sizeof(text), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min,
                 timeinfo.tm_sec);
        g_clock_sec = timeinfo.tm_sec;
    } else {
        strncpy(text, "--:--:--", sizeof(text) - 1);
        text[sizeof(text) - 1] = '\0';
        g_clock_sec = -2;
    }

    // 400x240：8 字 * 6px，左右留 8px → sx=8；上下留 8px → sy=28，铺满屏幕
    constexpr int margin = 8;
    constexpr int chars = 8;
    const int sx = (LS027_W - margin * 2) / (chars * LS027_CLASSIC_W);
    const int sy = (LS027_H - margin * 2) / LS027_CLASSIC_H;
    const int tw = chars * LS027_CLASSIC_W * sx;
    const int th = LS027_CLASSIC_H * sy;
    g_lcd.clearDisplayBuffer();
    resetLcdText();
    g_lcd.setTextSize(static_cast<uint8_t>(sx), static_cast<uint8_t>(sy));
    g_lcd.setCursor((LS027_W - tw) / 2, (LS027_H - th) / 2);
    g_lcd.print(text);
    resetLcdText();
}

static void drawFullClock() {
    struct tm timeinfo{};
    const char* source = "none";
    const bool ok = readLs027Time(timeinfo, source);
    if (!ensureCanvas()) {
        drawDigitalClock(false);
        return;
    }
    g_canvas.fillScreen(TFT_WHITE);
    applyCanvasFont(&fonts::Font2, 1);
    g_canvas.setCursor(12, 10);
    if (ok) {
        g_canvas.print(LS027_WDAY[timeinfo.tm_wday]);
    } else {
        g_canvas.print("NO TIME");
    }

    applyCanvasFont(&fonts::Font0, 1);
    g_canvas.setCursor(12, 36);
    if (ok) {
        char date_buf[24];
        snprintf(date_buf, sizeof(date_buf), "%04d-%02d-%02d", timeinfo.tm_year + 1900,
                 timeinfo.tm_mon + 1, timeinfo.tm_mday);
        g_canvas.print(date_buf);
    } else {
        g_canvas.print("set time in Time app");
    }

    applyCanvasFont(&fonts::Font7, 1);
    char time_buf[16];
    if (ok) {
        snprintf(time_buf, sizeof(time_buf), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min,
                 timeinfo.tm_sec);
        g_clock_sec = timeinfo.tm_sec;
    } else {
        strncpy(time_buf, "--:--:--", sizeof(time_buf) - 1);
        time_buf[sizeof(time_buf) - 1] = '\0';
    }
    const int tw = g_canvas.textWidth(time_buf);
    g_canvas.setCursor((LS027_W - tw) / 2, 78);
    g_canvas.print(time_buf);

    applyCanvasFont(&fonts::Font2, 1);
    g_canvas.setCursor(12, 168);
    g_canvas.print("src ");
    g_canvas.print(source);
    g_canvas.setCursor(12, 192);
    g_canvas.print("tz  ");
    g_canvas.print(getAppTimezone());
    applyCanvasFont(&fonts::Font0, 1);
    g_canvas.setCursor(12, 220);
    g_canvas.print("[] cycle clock faces");
    blitCanvasToLcd();
}

static uint32_t stopwatchElapsedMs() {
    if (g_sw_running) {
        return g_sw_accum_ms + (millis() - g_sw_start_ms);
    }
    return g_sw_accum_ms;
}

static void drawStopwatchPage() {
    const uint32_t elapsed = stopwatchElapsedMs();
    const uint32_t minutes = elapsed / 60000u;
    const uint32_t seconds = (elapsed / 1000u) % 60u;
    const uint32_t millis_part = elapsed % 1000u;
    char time_buf[20];
    snprintf(time_buf, sizeof(time_buf), "%02lu:%02lu.%03lu", static_cast<unsigned long>(minutes),
             static_cast<unsigned long>(seconds), static_cast<unsigned long>(millis_part));
    char fps_buf[32];
    snprintf(fps_buf, sizeof(fps_buf), "%u fps  %u ms", static_cast<unsigned>(g_sw_fps),
             static_cast<unsigned>(g_sw_frame_ms));

    // 默认字体等比放大：先铺满可用宽度，高度按同一倍率适配；只擦时间带
    constexpr int margin = 8;
    constexpr int chars = 9; // MM:SS.mmm
    constexpr int time_y = 56;
    const int scale = (LS027_W - margin * 2) / (chars * LS027_CLASSIC_W);
    const int tw = chars * LS027_CLASSIC_W * scale;
    const int th = LS027_CLASSIC_H * scale;
    const int fps_y = time_y + th + 16;

    if (!g_sw_page_ready) {
        g_lcd.clearDisplayBuffer();
        resetLcdText();
        g_lcd.setTextSize(1);
        g_lcd.setCursor(12, LS027_H - 16);
        g_lcd.print("BtnGO pause");
        g_sw_page_ready = true;
        g_sw_drawn_running = !g_sw_running;
        g_sw_drawn_fps = 0xFFFF;
        g_sw_drawn_frame_ms = 0xFFFF;
    }

    if (g_sw_drawn_running != g_sw_running) {
        resetLcdText();
        g_lcd.fillRect(0, 8, LS027_W, 20, LS027_WHITE);
        g_lcd.setTextSize(2);
        g_lcd.setCursor(12, 10);
        g_lcd.print(g_sw_running ? "STOPWATCH RUN" : "STOPWATCH PAUSE");
        g_sw_drawn_running = g_sw_running;
    }

    resetLcdText();
    g_lcd.fillRect(0, time_y, LS027_W, th, LS027_WHITE);
    g_lcd.setTextSize(static_cast<uint8_t>(scale));
    g_lcd.setCursor((LS027_W - tw) / 2, time_y);
    g_lcd.print(time_buf);

    if (g_sw_drawn_fps != g_sw_fps || g_sw_drawn_frame_ms != g_sw_frame_ms) {
        resetLcdText();
        g_lcd.fillRect(0, fps_y, LS027_W, 20, LS027_WHITE);
        g_lcd.setTextSize(2);
        g_lcd.setCursor(12, fps_y);
        g_lcd.print(fps_buf);
        g_sw_drawn_fps = g_sw_fps;
        g_sw_drawn_frame_ms = g_sw_frame_ms;
    }
}

static void resetStopwatch() {
    g_sw_running = true;
    g_sw_accum_ms = 0;
    g_sw_start_ms = millis();
    g_sw_fps_window_ms = millis();
    g_sw_frames = 0;
    g_sw_fps = 0;
    g_sw_frame_ms = 0;
    g_sw_page_ready = false;
}

static void toggleStopwatch() {
    if (g_pattern != Ls027Pattern::Stopwatch) {
        return;
    }
    if (g_sw_running) {
        g_sw_accum_ms += millis() - g_sw_start_ms;
        g_sw_running = false;
    } else {
        g_sw_start_ms = millis();
        g_sw_running = true;
        g_sw_fps_window_ms = millis();
        g_sw_frames = 0;
    }
}

static void drawClockFace() {
    switch (g_pattern) {
        case Ls027Pattern::ClockLarge:
            drawDigitalClock(true);
            break;
        case Ls027Pattern::ClockSmall:
            drawDigitalClock(false);
            break;
        case Ls027Pattern::ClockFull:
            drawFullClock();
            break;
        case Ls027Pattern::ClockHuge:
            drawHugeClock();
            break;
        case Ls027Pattern::Clock:
        default:
            drawAnalogClock();
            break;
    }
}

static int ls027DaysInMonth(const int year, const int month) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 30;
    }
    if (month == 2) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return kDays[month - 1];
}

static int ls027FirstWeekday(const int year, const int month) {
    struct tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = 1;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    if (mktime(&t) == static_cast<time_t>(-1)) {
        return 0;
    }
    return t.tm_wday;
}

static void refreshLs027CalendarToday() {
    struct tm timeinfo{};
    const char* source = "none";
    if (!readLs027Time(timeinfo, source)) {
        g_cal_has_today = false;
        return;
    }
    g_cal_today_y = timeinfo.tm_year + 1900;
    g_cal_today_m = timeinfo.tm_mon + 1;
    g_cal_today_d = timeinfo.tm_mday;
    g_cal_has_today = true;
}

static void jumpLs027CalendarToday() {
    refreshLs027CalendarToday();
    if (g_cal_has_today) {
        g_cal_year = g_cal_today_y;
        g_cal_month = g_cal_today_m;
    }
}

static void shiftLs027CalendarMonth(const int delta) {
    int m = g_cal_month + delta;
    int y = g_cal_year;
    while (m < 1) {
        m += 12;
        y--;
    }
    while (m > 12) {
        m -= 12;
        y++;
    }
    if (y < 1970) {
        y = 1970;
        m = 1;
    }
    if (y > 2099) {
        y = 2099;
        m = 12;
    }
    g_cal_year = y;
    g_cal_month = m;
}

static void drawCalendarPage() {
    refreshLs027CalendarToday();
    const int week_start =
        getAppConfig().week_start == WeekStartDay::Monday ? 1 : 0;
    constexpr int cols = 7;
    constexpr int rows = 6;
    constexpr int grid_top = 52;
    const int cell_w = LS027_W / cols;
    const int cell_h = (LS027_H - grid_top) / rows;
    const int dim = ls027DaysInMonth(g_cal_year, g_cal_month);
    const int first_weekday = ls027FirstWeekday(g_cal_year, g_cal_month);
    const int start = (first_weekday - week_start + cols) % cols;
    const bool mark_today =
        g_cal_has_today && g_cal_year == g_cal_today_y && g_cal_month == g_cal_today_m;

    g_lcd.clearDisplayBuffer();
    resetLcdText();
    g_lcd.setTextSize(3);
    g_lcd.setTextColor(LS027_BLACK);
    char title[20];
    snprintf(title, sizeof(title), "%d %s", g_cal_year, LS027_CAL_MON[g_cal_month - 1]);
    const int tw = static_cast<int>(strlen(title)) * LS027_CLASSIC_W * 3;
    g_lcd.setCursor((LS027_W - tw) / 2, 6);
    g_lcd.print(title);

    g_lcd.setTextSize(2);
    for (int c = 0; c < cols; ++c) {
        const int weekday = (week_start + c) % cols;
        const int x = c * cell_w + (cell_w - 24) / 2;
        g_lcd.setCursor(x, 32);
        g_lcd.print(LS027_CAL_WD[weekday]);
    }

    for (int day = 1; day <= dim; ++day) {
        const int idx = start + day - 1;
        const int row = idx / cols;
        const int col = idx % cols;
        if (row >= rows) {
            break;
        }
        const int x = col * cell_w;
        const int y = grid_top + row * cell_h;
        char buf[4];
        snprintf(buf, sizeof(buf), "%d", day);
        const int dw = static_cast<int>(strlen(buf)) * LS027_CLASSIC_W * 2;
        const int tx = x + (cell_w - dw) / 2;
        const int ty = y + (cell_h - 16) / 2;
        if (mark_today && day == g_cal_today_d) {
            g_lcd.fillRect(x + 4, y + 2, cell_w - 8, cell_h - 4, LS027_BLACK);
            g_lcd.setTextColor(LS027_WHITE);
        } else {
            g_lcd.setTextColor(LS027_BLACK);
        }
        g_lcd.setTextSize(2);
        g_lcd.setCursor(tx, ty);
        g_lcd.print(buf);
    }

    if (!g_cal_has_today) {
        resetLcdText();
        g_lcd.setCursor(8, LS027_H - 12);
        g_lcd.print("clock unset");
    }
}

static bool loadLs027MijiaIcon(const char* model, uint16_t* out) {
    const char* basename = deviceIconBasenameForModel(model);
    char rgb_path[48];
    snprintf(rgb_path, sizeof(rgb_path), "%s/%s.rgb565", DEVICE_ICON_NATIVE_DIR, basename);
    if (loadRgb565File(rgb_path, out, DEVICE_ICON_NATIVE_PX, DEVICE_ICON_NATIVE_PX)) {
        return true;
    }
    return decodePngToRgb565(deviceIconPathForModel(model, false), out, DEVICE_ICON_NATIVE_PX,
                             DEVICE_ICON_NATIVE_PX);
}

static void blitLs027MijiaIcon(const uint16_t* px, const int x, const int y) {
    for (int iy = 0; iy < DEVICE_ICON_NATIVE_PX; ++iy) {
        for (int ix = 0; ix < DEVICE_ICON_NATIVE_PX; ++ix) {
            const uint16_t c = px[iy * DEVICE_ICON_NATIVE_PX + ix];
            const int r = (c >> 11) & 31;
            const int g = (c >> 5) & 63;
            const int b = c & 31;
            if (r + (g >> 1) + b > 10) {
                g_lcd.drawPixel(x + ix, y + iy, LS027_BLACK);
            }
        }
    }
}

static int ls027MijiaItemCount() {
    const int devices = getAppConfig().device_count;
    if (devices > 0) {
        return devices;
    }
    int n = 0;
    while (LS027_MIJIA_CATALOG[n] != nullptr) {
        ++n;
    }
    return n;
}

static int ls027MijiaPageCount() {
    const int n = ls027MijiaItemCount();
    return n <= 0 ? 1 : (n + LS027_MIJIA_PAGE - 1) / LS027_MIJIA_PAGE;
}

static void drawMijiaPage() {
    const int page_count = ls027MijiaPageCount();
    if (g_mijia_page >= page_count) {
        g_mijia_page = 0;
    }
    const int start = g_mijia_page * LS027_MIJIA_PAGE;
    const int total = ls027MijiaItemCount();
    const bool from_config = getAppConfig().device_count > 0;
    uint16_t* icon_px = static_cast<uint16_t*>(
        malloc(static_cast<size_t>(DEVICE_ICON_NATIVE_PX) * DEVICE_ICON_NATIVE_PX * 2u));

    g_lcd.clearDisplayBuffer();
    resetLcdText();
    g_lcd.setTextSize(2);
    g_lcd.setTextColor(LS027_BLACK);
    g_lcd.setCursor(8, 6);
    g_lcd.print(from_config ? "MIJIA DEVICES" : "MIJIA ICONS");
    char page_buf[16];
    snprintf(page_buf, sizeof(page_buf), "%d/%d", g_mijia_page + 1, page_count);
    g_lcd.setCursor(LS027_W - 8 - static_cast<int>(strlen(page_buf)) * 12, 6);
    g_lcd.print(page_buf);

    constexpr int icon = DEVICE_ICON_NATIVE_PX;
    const int gap_x = (LS027_W - LS027_MIJIA_COLS * icon) / (LS027_MIJIA_COLS + 1);
    constexpr int origin_y = 28;
    constexpr int row_h = 104;

    for (int slot = 0; slot < LS027_MIJIA_PAGE; ++slot) {
        const int item = start + slot;
        if (item >= total) {
            break;
        }
        const int col = slot % LS027_MIJIA_COLS;
        const int row = slot / LS027_MIJIA_COLS;
        const int x = gap_x + col * (icon + gap_x);
        const int y = origin_y + row * row_h;
        const char* model = nullptr;
        const char* label = "device";
        if (from_config) {
            const MijiaDevice& dev = getAppConfig().devices[item];
            model = dev.model;
            label = mijiaDeviceDisplayName(dev);
        } else {
            model = LS027_MIJIA_CATALOG[item];
            label = model;
        }
        bool drawn = false;
        if (icon_px != nullptr && loadLs027MijiaIcon(model, icon_px)) {
            blitLs027MijiaIcon(icon_px, x, y);
            drawn = true;
        }
        if (!drawn) {
            g_lcd.drawRect(x, y, icon, icon, LS027_BLACK);
        }
        g_lcd.setTextSize(1);
        g_lcd.setTextColor(LS027_BLACK);
        char name[12];
        snprintf(name, sizeof(name), "%.10s", label);
        const int nw = static_cast<int>(strlen(name)) * LS027_CLASSIC_W;
        g_lcd.setCursor(x + (icon - nw) / 2, y + icon + 4);
        g_lcd.print(name);
    }
    if (icon_px != nullptr) {
        free(icon_px);
    }
}

static void applyPattern() {
    resetLcdText();
    g_sw_page_ready = false;
    switch (g_pattern) {
        case Ls027Pattern::Check1:
            drawCheckerPattern(1);
            break;
        case Ls027Pattern::Check2:
            drawCheckerPattern(2);
            break;
        case Ls027Pattern::Check4:
            drawCheckerPattern(4);
            break;
        case Ls027Pattern::SolidBlack:
            drawSolidBlack();
            break;
        case Ls027Pattern::SolidSplit:
            drawSolidSplit();
            break;
        case Ls027Pattern::Snow:
            initSnow();
            drawSnowFrame();
            break;
        case Ls027Pattern::Fireworks:
            initFireworks();
            drawFireworksFrame();
            break;
        case Ls027Pattern::Bars:
            drawBarsPattern();
            break;
        case Ls027Pattern::Fonts:
            drawFontPage();
            break;
        case Ls027Pattern::Clock:
        case Ls027Pattern::ClockLarge:
        case Ls027Pattern::ClockSmall:
        case Ls027Pattern::ClockFull:
        case Ls027Pattern::ClockHuge:
            g_clock_sec = -1;
            drawClockFace();
            break;
        case Ls027Pattern::Stopwatch:
            resetStopwatch();
            drawStopwatchPage();
            break;
        case Ls027Pattern::Calendar:
            jumpLs027CalendarToday();
            drawCalendarPage();
            break;
        case Ls027Pattern::Mijia:
            g_mijia_page = 0;
            drawMijiaPage();
            break;
        case Ls027Pattern::Grid:
        default:
            drawGridPattern();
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

static void sendLs027Line(const uint8_t* buf, const int y) {
    uint8_t line[LS027_BPL + 2];
    line[0] = static_cast<uint8_t>(y + 1);
    memcpy(line + 1, buf + y * LS027_BPL, LS027_BPL);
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
    lines[n++] = appHelpKey('1', "grid test pattern");
    lines[n++] = appHelpKey('2', "1x1 checker");
    lines[n++] = appHelpKey('3', "2x2 checker");
    lines[n++] = appHelpKey('4', "4x4 checker");
    lines[n++] = appHelpKey('5', "solid black");
    lines[n++] = appHelpKey('6', "solid split blocks");
    lines[n++] = appHelpKey('7', "snow animation");
    lines[n++] = appHelpKey('8', "fireworks animation");
    lines[n++] = appHelpKey('9', "vertical bars");
    lines[n++] = appHelpKey('f', "Adafruit GFX library fonts");
    lines[n++] = appHelpKey('t', "analog clock, second hand");
    lines[n++] = appHelpKey('l', "large font clock");
    lines[n++] = appHelpKey('s', "small font clock");
    lines[n++] = appHelpKey('d', "full date / time / source");
    lines[n++] = appHelpKey('b', "near full-screen clock");
    lines[n++] = appHelpKey('p', "stopwatch MM:SS.mmm, fast refresh");
    lines[n++] = appHelpKey('a', "month calendar");
    lines[n++] = appHelpKey('m', "Mijia device icons");
    lines[n++] = appHelpText("[] / arrows: font, clock, month, page");
    lines[n++] = appHelpText("calendar: t today, - = year");
    lines[n++] = appHelpBadge("BtnGO", "stopwatch pause / run");
    lines[n++] = appHelpKey('r', "redraw / re-init panel");
    lines[n++] = appHelpKey('w', "pin map");
    lines[n++] = appHelpKey('c', "clear to white");
    lines[n++] = appHelpKey('i', "invert framebuffer");
    lines[n++] = appHelpKey('o', "DISP on / off");
    lines[n++] = appHelpText("SPI 2 MHz, LSB first, Mode 0");
    lines[n++] = appHelpText("VCOM toggled every refresh");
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
    if (g_help_visible || g_view != Ls027View::Live) {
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

static void cyclePattern(const Ls027Pattern pattern) {
    g_pattern = pattern;
    if (g_ok) {
        applyPattern();
        refreshPanel();
        g_last_anim_ms = millis();
        g_last_clock_ms = millis();
        setLs027Status(patternName(pattern));
    }
    drawLs027Screen();
}

static Ls027Pattern nextClockPattern(const int delta) {
    static const Ls027Pattern kFaces[] = {Ls027Pattern::Clock, Ls027Pattern::ClockLarge,
                                          Ls027Pattern::ClockSmall, Ls027Pattern::ClockFull,
                                          Ls027Pattern::ClockHuge};
    constexpr int n = 5;
    int idx = 0;
    for (int i = 0; i < n; ++i) {
        if (kFaces[i] == g_pattern) {
            idx = i;
            break;
        }
    }
    idx = (idx + delta + n) % n;
    return kFaces[idx];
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

static void stepAnimation() {
    if (g_pattern == Ls027Pattern::Snow) {
        stepSnow();
        drawSnowFrame();
        return;
    }
    if (g_pattern == Ls027Pattern::Fireworks) {
        stepFireworks();
        drawFireworksFrame();
    }
}

} // namespace

void enterLs027App() {
    leaveLs027App();
    g_app_open = true;
    g_help_visible = false;
    g_help_page = 0;
    g_view = Ls027View::Live;
    g_pattern = Ls027Pattern::Grid;
    g_refresh_count = 0;
    setLs027Status("init...");
    if (!beginPanel()) {
        g_view = Ls027View::Wire;
    }
    drawLs027Screen();
}

void leaveLs027App() {
    g_help_visible = false;
    g_app_open = false;
    g_sw_running = false;
    releaseCanvas();
    setDispPin(false);
    idleChipSelect();
}

void updateLs027App() {
    if (!g_ok || !g_app_open) {
        return;
    }
    const uint32_t now = millis();
    if (g_pattern == Ls027Pattern::Stopwatch) {
        const bool btn_a = M5Cardputer.BtnA.wasPressed();
        if (!g_help_visible && btn_a) {
            toggleStopwatch();
            drawStopwatchPage();
            refreshPanel();
            refreshLivePage();
        }
        if (g_sw_running) {
            const uint32_t t0 = millis();
            drawStopwatchPage();
            refreshPanel();
            g_sw_frame_ms = static_cast<uint16_t>(millis() - t0);
            ++g_sw_frames;
            if (now - g_sw_fps_window_ms >= 1000) {
                g_sw_fps = g_sw_frames;
                g_sw_frames = 0;
                g_sw_fps_window_ms = now;
                refreshLivePage();
            }
        } else if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
            refreshPanel();
            refreshLivePage();
        }
        return;
    }
    if (isClockPattern(g_pattern)) {
        if (now - g_last_clock_ms >= LS027_CLOCK_MS) {
            struct tm timeinfo{};
            const char* source = "none";
            const bool ok = readLs027Time(timeinfo, source);
            const int sec = ok ? timeinfo.tm_sec : -2;
            if (sec != g_clock_sec) {
                drawClockFace();
                refreshPanel();
                refreshLivePage();
            }
            g_last_clock_ms = now;
        }
        if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
            refreshPanel();
            refreshLivePage();
        }
        return;
    }
    if (isAnimPattern(g_pattern)) {
        if (now - g_last_anim_ms >= LS027_ANIM_MS) {
            stepAnimation();
            refreshPanel();
            g_last_anim_ms = now;
            refreshLivePage();
        }
        return;
    }
    if (g_pattern == Ls027Pattern::Calendar) {
        if (now - g_last_clock_ms >= 30000) {
            const int py = g_cal_today_y;
            const int pm = g_cal_today_m;
            const int pd = g_cal_today_d;
            const bool ph = g_cal_has_today;
            refreshLs027CalendarToday();
            if (ph != g_cal_has_today || py != g_cal_today_y || pm != g_cal_today_m ||
                pd != g_cal_today_d) {
                drawCalendarPage();
                refreshPanel();
                refreshLivePage();
            }
            g_last_clock_ms = now;
        }
        if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
            refreshPanel();
            refreshLivePage();
        }
        return;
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
        if (c == '1') {
            cyclePattern(Ls027Pattern::Grid);
            return;
        }
        if (c == '2') {
            cyclePattern(Ls027Pattern::Check1);
            return;
        }
        if (c == '3') {
            cyclePattern(Ls027Pattern::Check2);
            return;
        }
        if (c == '4') {
            cyclePattern(Ls027Pattern::Check4);
            return;
        }
        if (c == '5') {
            cyclePattern(Ls027Pattern::SolidBlack);
            return;
        }
        if (c == '6') {
            cyclePattern(Ls027Pattern::SolidSplit);
            return;
        }
        if (c == '7') {
            cyclePattern(Ls027Pattern::Snow);
            return;
        }
        if (c == '8') {
            cyclePattern(Ls027Pattern::Fireworks);
            return;
        }
        if (c == '9') {
            cyclePattern(Ls027Pattern::Bars);
            return;
        }
        if (c == 'f') {
            cyclePattern(Ls027Pattern::Fonts);
            return;
        }
        if (c == 't') {
            if (g_pattern == Ls027Pattern::Calendar) {
                jumpLs027CalendarToday();
                drawCalendarPage();
                refreshPanel();
                setLs027Status("today");
                drawLs027Screen();
                return;
            }
            cyclePattern(Ls027Pattern::Clock);
            return;
        }
        if (g_pattern == Ls027Pattern::Calendar && (c == '-' || c == '=')) {
            g_cal_year += (c == '=') ? 1 : -1;
            if (g_cal_year < 1970) {
                g_cal_year = 1970;
            }
            if (g_cal_year > 2099) {
                g_cal_year = 2099;
            }
            drawCalendarPage();
            refreshPanel();
            setLs027Status("calendar");
            drawLs027Screen();
            return;
        }
        if (c == 'l') {
            cyclePattern(Ls027Pattern::ClockLarge);
            return;
        }
        if (c == 's') {
            cyclePattern(Ls027Pattern::ClockSmall);
            return;
        }
        if (c == 'd') {
            cyclePattern(Ls027Pattern::ClockFull);
            return;
        }
        if (c == 'b') {
            cyclePattern(Ls027Pattern::ClockHuge);
            return;
        }
        if (c == 'p') {
            cyclePattern(Ls027Pattern::Stopwatch);
            return;
        }
        if (c == 'a') {
            cyclePattern(Ls027Pattern::Calendar);
            return;
        }
        if (c == 'm') {
            cyclePattern(Ls027Pattern::Mijia);
            return;
        }
        if (c == 'c') {
            if (g_ok) {
                g_pattern = Ls027Pattern::Grid;
                clearPanelWhite();
                ++g_refresh_count;
                g_last_vcom_ms = millis();
                setLs027Status("cleared");
            }
            drawLs027Screen();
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

    const int delta = getDemoNavDelta(status);
    if (delta == 0 || !g_ok) {
        return;
    }
    if (g_pattern == Ls027Pattern::Fonts) {
        const int font_count = ls027GfxFontCount();
        g_font_index = (g_font_index + delta + font_count) % font_count;
        drawFontPage();
        refreshPanel();
        setLs027Status(ls027GfxFontName(g_font_index));
        drawLs027Screen();
        return;
    }
    if (isClockPattern(g_pattern)) {
        cyclePattern(nextClockPattern(delta));
        return;
    }
    if (g_pattern == Ls027Pattern::Calendar) {
        shiftLs027CalendarMonth(delta);
        drawCalendarPage();
        refreshPanel();
        setLs027Status("calendar");
        drawLs027Screen();
        return;
    }
    if (g_pattern == Ls027Pattern::Mijia) {
        const int pages = ls027MijiaPageCount();
        g_mijia_page = (g_mijia_page + delta + pages) % pages;
        drawMijiaPage();
        refreshPanel();
        setLs027Status("mijia");
        drawLs027Screen();
    }
}

bool closeLs027Help() {
    if (!g_help_visible) {
        return false;
    }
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
        g_view = Ls027View::Live;
        drawLs027Screen();
        return true;
    }
    return false;
}

bool isLs027StopwatchActive() {
    return g_app_open && g_ok && g_pattern == Ls027Pattern::Stopwatch && g_sw_running &&
           !g_help_visible;
}

void getLs027ShotFeature(char* out, const size_t out_len) {
    if (out == nullptr || out_len == 0) {
        return;
    }
    const char* feature = "live";
    if (g_help_visible) {
        feature = "help";
    } else if (g_view == Ls027View::Wire) {
        feature = "wire";
    } else if (g_pattern == Ls027Pattern::Snow) {
        feature = "snow";
    } else if (g_pattern == Ls027Pattern::Fireworks) {
        feature = "fireworks";
    } else if (g_pattern == Ls027Pattern::Fonts) {
        feature = "fonts";
    } else if (g_pattern == Ls027Pattern::Clock) {
        feature = "clock";
    } else if (g_pattern == Ls027Pattern::ClockLarge) {
        feature = "clock-large";
    } else if (g_pattern == Ls027Pattern::ClockSmall) {
        feature = "clock-small";
    } else if (g_pattern == Ls027Pattern::ClockFull) {
        feature = "clock-full";
    } else if (g_pattern == Ls027Pattern::ClockHuge) {
        feature = "clock-huge";
    } else if (g_pattern == Ls027Pattern::Stopwatch) {
        feature = "stopwatch";
    } else if (g_pattern == Ls027Pattern::Calendar) {
        feature = "calendar";
    } else if (g_pattern == Ls027Pattern::Mijia) {
        feature = "mijia";
    }
    strncpy(out, feature, out_len - 1);
    out[out_len - 1] = '\0';
}
