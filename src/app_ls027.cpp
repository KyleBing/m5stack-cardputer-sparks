#include "app_ls027.h"
#include "app_common.h"
#include "app_connectivity.h"
#include "app_countdown.h"
#include "app_ex_i2c.h"
#include "app_header.h"
#include "ls027_ui.h"
#include <Adafruit_SharpMem.h>
#include <SPI.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <soc/gpio_struct.h>
#include <soc/usb_serial_jtag_reg.h>
#include <sys/time.h>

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
// 时钟每秒只刷一次，顺带翻转 VCOM（规格 fCOM ≥ 0.5 Hz，即至少每秒翻转一次）
static constexpr uint32_t LS027_CLOCK_MS = 1000;
static constexpr uint32_t LS027_CLOCK_CPU_MHZ = 80; // 再低会改变 APB，影响 SPI / I2C
static constexpr uint32_t LS027_CLOCK_POLL_MS = 20;
static constexpr int LS027_KEY_INT = 11; // TCA8418 INT，低电平表示有按键事件
static constexpr int LS027_BTNA_PIN = 0;  // 侧边 BtnA，低电平按下
static constexpr uint32_t LS027_BAT_MS = 60000;
static constexpr uint32_t LS027_I2C_HZ = 400000;
static constexpr uint8_t LS027_BMI270_CHIP_ID = 0x24;
static constexpr uint8_t LS027_BMI270_PWR_CONF = 0x7C;
static constexpr uint8_t LS027_BMI270_PWR_CTRL = 0x7D;
static constexpr uint8_t LS027_ES8311_ADDR = 0x18;
static constexpr uint8_t LS027_TCA8418_ADDR = 0x34;
static constexpr uint8_t LS027_TCA8418_INT_STAT = 0x02;
static constexpr uint8_t LS027_TCA8418_KEY_LCK_EC = 0x03;
static constexpr int LS027_BAT_SAMPLES = 8;
static constexpr uint32_t LS027_TOAST_MS = 1500;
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
static int g_help_page = 0;
static int g_wire_page = 0;
static Ls027View g_view = Ls027View::Live;
static Ls027Pattern g_pattern = Ls027Pattern::PxClock;
static bool g_cleared = false;
static uint16_t g_refresh_count = 0;
static uint32_t g_last_vcom_ms = 0;
static char g_status_msg[48] = "";
static uint8_t g_vcom = LS027_VCOM_BIT;
static uint8_t* g_sent_buf = nullptr;
static bool g_sent_valid = false;
static char g_toast_msg[48] = "";
static bool g_toast_visible = false;
static uint32_t g_toast_start_ms = 0;
static bool g_invert = false; // 测试图以外页面的反色
static int g_font_index = 0;
static int g_clock_dot = 5;
static uint32_t g_next_clock_ms = 0;
static char g_clock_text[16] = "";
static char g_clock_date[24] = "";
static uint32_t g_saved_cpu_mhz = 0; // 非 0 表示时钟页已降频
static bool g_clock_power_on = false;
static bool g_usb_online = false;
static bool g_show_unplug = false;
static time_t g_unplug_epoch = 0;
static uint32_t g_unplug_ms = 0;
static int g_unplug_mv = 0;
static int g_unplug_level = -1;
static char g_unplug_line[48] = "";
static uint8_t g_bmi_addr = 0;
static uint8_t g_bmi_pwr_ctrl = 0x0E;
static bool g_imu_suspended = false;
static int g_bat_mv = 0;
static int g_bat_level = -1;
static bool g_bat_sampled = false;
static uint32_t g_bat_ms = 0;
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
    snprintf(g_status_msg, sizeof(g_status_msg), "%s", msg);
}

static void showToast(const char* msg) {
    snprintf(g_toast_msg, sizeof(g_toast_msg), "%s", msg);
    g_toast_visible = true;
    g_toast_start_ms = millis();
}

static bool overlayVisible() {
    return g_help_visible || g_view != Ls027View::Live;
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
            return "秒表";
        case Ls027Pattern::PxTimer:
            return "倒计时";
        case Ls027Pattern::PxClock:
            return "时钟";
        case Ls027Pattern::Test:
            return "测试图";
        case Ls027Pattern::Fonts:
        default:
            return "字体展示";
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
            return "1x1 棋盘格";
        case Ls027Test::Check2:
            return "2x2 棋盘格";
        case Ls027Test::Check4:
            return "4x4 棋盘格";
        case Ls027Test::SolidBlack:
            return "全黑";
        case Ls027Test::SolidSplit:
            return "黑白分块";
        case Ls027Test::Snow:
            return "下雪";
        case Ls027Test::Fireworks:
            return "烟花";
        case Ls027Test::Bars:
            return "竖条纹";
        case Ls027Test::Grid:
        default:
            return "网格";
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

// 临时提示用英文，帮助页里的最近操作用中文
static void setTestStatus() {
    static const char* const kNames[] = {"GRID",  "1x1",  "2x2",       "4x4", "BLACK",
                                         "SPLIT", "SNOW", "FIREWORKS", "BARS"};
    const int index = static_cast<int>(g_test);
    const int count = static_cast<int>(Ls027Test::Count);
    char msg[48];
    snprintf(msg, sizeof(msg), "%d/%d %s%s", index + 1, count, testName(g_test),
             g_test_invert ? "（反色）" : "");
    setLs027Status(msg);
    snprintf(msg, sizeof(msg), "%d/%d %s%s", index + 1, count, kNames[index],
             g_test_invert ? " INV" : "");
    showToast(msg);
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

static void drawPixelDigits(const char* text, const int dot = 3) {
    const int y = pixelTextY(dot);
    g_lcd.fillRect(0, y, LS027_W, LS027_CLASSIC_H * (dot + LS027_PX_GAP), LS027_WHITE);
    drawPixelText((LS027_W - pixelTextWidth(text, dot)) / 2, y, text, dot);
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

static void formatPxStopwatch(const uint32_t elapsed, char* text, const size_t len) {
    const unsigned long hours = elapsed / 3600000u;
    const unsigned long minutes = (elapsed / 60000u) % 60u;
    const unsigned long seconds = (elapsed / 1000u) % 60u;
    const unsigned long ms = elapsed % 1000u;
    if (hours > 0) {
        snprintf(text, len, "%lu:%02lu:%02lu.%03lu", hours, minutes, seconds, ms);
    } else {
        snprintf(text, len, "%02lu:%02lu.%03lu", minutes, seconds, ms);
    }
}

static void drawPxStopwatch() {
    const uint32_t elapsed = pxStopwatchElapsedMs();
    char text[20];
    formatPxStopwatch(elapsed, text, sizeof(text));
    const char* status = g_pxsw_running ? "RUN" : (elapsed > 0 ? "PAUSE" : "READY");
    drawPixelTimePage("STOPWATCH", text, status, "BtnGO start/pause   x reset");
}

// 运行中只重画数字，保持毫秒刷新速度
static void drawPxStopwatchDigits() {
    char text[20];
    formatPxStopwatch(pxStopwatchElapsedMs(), text, sizeof(text));
    drawPixelDigits(text);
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

static bool clockActive() {
    return g_app_open && g_ok && g_pattern == Ls027Pattern::PxClock && !g_cleared &&
           !overlayVisible();
}

static m5::IMU_Base* clockImuInstance() {
    if (!M5.Imu.isEnabled() || M5.Imu.getType() != m5::imu_bmi270) {
        return nullptr;
    }
    return M5.Imu.getImuInstancePtr(0);
}

static void suspendClockImu() {
    if (g_imu_suspended) {
        return;
    }
    m5::IMU_Base* imu = clockImuInstance();
    if (imu == nullptr) {
        return;
    }
    g_bmi_addr = imu->getAddress();
    if (imu->readRegister8(0x00) != LS027_BMI270_CHIP_ID) {
        g_bmi_addr = 0;
        return;
    }
    g_bmi_pwr_ctrl = imu->readRegister8(LS027_BMI270_PWR_CTRL);
    imu->writeRegister8(LS027_BMI270_PWR_CTRL, 0x00);
    imu->writeRegister8(LS027_BMI270_PWR_CONF, 0x01); // advanced power save
    g_imu_suspended = true;
}

static void resumeClockImu() {
    if (!g_imu_suspended) {
        return;
    }
    m5::IMU_Base* imu = clockImuInstance();
    if (imu != nullptr) {
        imu->writeRegister8(LS027_BMI270_PWR_CONF, 0x00);
        delay(1);
        imu->writeRegister8(LS027_BMI270_PWR_CTRL, g_bmi_pwr_ctrl != 0 ? g_bmi_pwr_ctrl : 0x0E);
    } else if (g_bmi_addr != 0) {
        M5.In_I2C.writeRegister8(g_bmi_addr, LS027_BMI270_PWR_CONF, 0x00, LS027_I2C_HZ);
        delay(1);
        M5.In_I2C.writeRegister8(g_bmi_addr, LS027_BMI270_PWR_CTRL,
                                 g_bmi_pwr_ctrl != 0 ? g_bmi_pwr_ctrl : 0x0E, LS027_I2C_HZ);
    }
    g_imu_suspended = false;
}

// ADV 关扬声器时库不会真正关掉 ES8311，时钟页手动进待机
static void powerDownClockCodec() {
    if (M5Cardputer.Mic.isRunning()) {
        M5Cardputer.Mic.end();
    }
    releaseSpeakerQuiet();
    if (!M5.In_I2C.scanID(LS027_ES8311_ADDR, LS027_I2C_HZ)) {
        return;
    }
    M5.In_I2C.writeRegister8(LS027_ES8311_ADDR, 0x12, 0x02, LS027_I2C_HZ); // PDN_DAC
    M5.In_I2C.writeRegister8(LS027_ES8311_ADDR, 0x0E, 0x6A, LS027_I2C_HZ); // PDN PGA / modulator
    M5.In_I2C.writeRegister8(LS027_ES8311_ADDR, 0x0D, 0xFC, LS027_I2C_HZ); // analog power down
    M5.In_I2C.writeRegister8(LS027_ES8311_ADDR, 0x00, 0x1F, LS027_I2C_HZ); // CSM off
}

static void enterClockPower() {
    if (g_clock_power_on) {
        return;
    }
    const uint32_t mhz = getCpuFrequencyMhz();
    if (mhz > LS027_CLOCK_CPU_MHZ && setCpuFrequencyMhz(LS027_CLOCK_CPU_MHZ)) {
        g_saved_cpu_mhz = mhz;
    }
    if (WiFi.getMode() != WIFI_OFF) {
        forceShutdownStaWifi();
    }
    powerDownClockCodec();
    suspendClockImu();
    g_clock_power_on = true;
}

static void leaveClockPower() {
    if (!g_clock_power_on) {
        return;
    }
    resumeClockImu();
    if (g_saved_cpu_mhz != 0) {
        setCpuFrequencyMhz(g_saved_cpu_mhz);
        g_saved_cpu_mhz = 0;
    }
    g_clock_power_on = false;
}

static void syncClockPower() {
    if (clockActive()) {
        enterClockPower();
    } else {
        leaveClockPower();
    }
}

static uint8_t tca8418EventCount() {
    return M5.In_I2C.readRegister8(LS027_TCA8418_ADDR, LS027_TCA8418_KEY_LCK_EC, LS027_I2C_HZ) &
           0x0F;
}

// 不要把键盘 INT 改成电平中断：CHANGE 回调会被连续打爆，可能直接复位回菜单。
// light sleep 后若 FIFO 里还有事件，用 GPIO 状态位补一次边沿中断。
static void kickLs027KeyboardIsr() {
    if (tca8418EventCount() == 0) {
        if (digitalRead(LS027_KEY_INT) == LOW) {
            M5.In_I2C.writeRegister8(LS027_TCA8418_ADDR, LS027_TCA8418_INT_STAT, 0x01, LS027_I2C_HZ);
        }
        return;
    }
    GPIO.status_w1ts = (1u << LS027_KEY_INT);
    delay(1);
}

// USB-JTAG 在主机 SOF 下帧号会跳；拔掉后帧号停住。充电器没有 SOF，判断不到。
static bool usbHostConnected() {
    static bool inited = false;
    static uint32_t last_fram = 0;
    static uint32_t last_change_ms = 0;
    uint32_t fram = REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) & 0x7FFu;
    const uint32_t now = millis();
    if (!inited) {
        delay(2);
        const uint32_t fram2 = REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) & 0x7FFu;
        inited = true;
        last_fram = fram2;
        if (fram2 != fram) {
            last_change_ms = now;
            return true;
        }
        return false;
    }
    if (fram != last_fram) {
        last_fram = fram;
        last_change_ms = now;
        return true;
    }
    return last_change_ms != 0 && (now - last_change_ms) < 50;
}

static void formatBatterySnapshot(char* out, const size_t out_len, const int mv, const int level) {
    if (level < 0 || mv <= 0) {
        snprintf(out, out_len, "--");
        return;
    }
    const int cv = (mv + 5) / 10;
    snprintf(out, out_len, "%d.%02dV %d%%", cv / 100, cv % 100, level);
}

static void formatUnplugLine(char* out, const size_t out_len) {
    const uint32_t elapsed = (millis() - g_unplug_ms) / 1000u;
    const unsigned hours = elapsed / 3600u;
    const unsigned minutes = (elapsed / 60u) % 60u;
    const unsigned seconds = elapsed % 60u;
    char bat[16];
    formatBatterySnapshot(bat, sizeof(bat), g_unplug_mv, g_unplug_level);
    if (g_unplug_epoch > 1600000000) {
        struct tm local_tm{};
        localtime_r(&g_unplug_epoch, &local_tm);
        snprintf(out, out_len, "OFF %02d:%02d:%02d  RUN %02u:%02u:%02u  %s", local_tm.tm_hour,
                 local_tm.tm_min, local_tm.tm_sec, hours, minutes, seconds, bat);
    } else {
        snprintf(out, out_len, "OFF --:--:--  RUN %02u:%02u:%02u  %s", hours, minutes, seconds, bat);
    }
}

static void drawClockUnplugStatus() {
    if (!g_show_unplug) {
        g_unplug_line[0] = '\0';
        return;
    }
    formatUnplugLine(g_unplug_line, sizeof(g_unplug_line));
    g_lcd.fillRect(0, LS027_H - 18, LS027_W, 18, LS027_WHITE);
    drawCenteredLabel(LS027_H - 16, 1, g_unplug_line);
}

// 读一次电池电压和电量，不做 1 分钟节流
static void readClockBatteryNow(int& mv, int& level) {
    int sum = 0;
    for (int i = 0; i < LS027_BAT_SAMPLES; ++i) {
        sum += M5Cardputer.Power.getBatteryVoltage();
    }
    mv = sum / LS027_BAT_SAMPLES;
    if (mv > 0) {
        // 与 M5Unified 的 ADC 电量换算一致，保证百分比和电压对应
        level = constrain((mv - 3300) * 100 / 800, 0, 100);
    } else {
        mv = 0;
        level = -1;
    }
}

static void clearUnplugSnapshot() {
    g_show_unplug = false;
    g_unplug_epoch = 0;
    g_unplug_ms = 0;
    g_unplug_mv = 0;
    g_unplug_level = -1;
    g_unplug_line[0] = '\0';
}

// USB 主机掉线视为断电；插回后清掉提示并丢掉上次记录
static bool pollUsbPower() {
    const bool now_usb = usbHostConnected();
    bool changed = false;
    if (now_usb) {
        if (g_show_unplug) {
            clearUnplugSnapshot();
            changed = true;
        }
        g_usb_online = true;
        return changed;
    }
    if (g_usb_online) {
        g_usb_online = false;
        g_show_unplug = true;
        g_unplug_ms = millis();
        g_unplug_epoch = 0;
        struct tm timeinfo{};
        const char* source = "none";
        if (readLs027Time(timeinfo, source)) {
            g_unplug_epoch = mktime(&timeinfo);
        }
        // 充电电压会偏高，稍等再采样断电瞬间的电池读数
        delay(50);
        readClockBatteryNow(g_unplug_mv, g_unplug_level);
        g_bat_mv = g_unplug_mv;
        g_bat_level = g_unplug_level;
        g_bat_sampled = true;
        g_bat_ms = millis();
        changed = true;
    }
    return changed;
}

// gpio_wakeup_enable() 会把脚的中断类型改成电平触发。
// GPIO11 上挂着 TCA8418 的 CHANGE ISR；INT 保持低电平时会连续进中断，
// 约 300 ms 后 interrupt WDT 复位，看起来像回到主菜单。
static void restoreLs027KeyboardIrq() {
    const gpio_num_t key_int = static_cast<gpio_num_t>(LS027_KEY_INT);
    gpio_wakeup_disable(key_int);
    gpio_set_intr_type(key_int, GPIO_INTR_ANYEDGE);
    gpio_intr_enable(key_int);
}

static bool clockLightSleepMs(const uint32_t ms) {
    if (ms < 15) {
        return false;
    }
    const gpio_num_t key_int = static_cast<gpio_num_t>(LS027_KEY_INT);
    const gpio_num_t btn_a = static_cast<gpio_num_t>(LS027_BTNA_PIN);
    pinMode(LS027_KEY_INT, INPUT_PULLUP);
    // 先关掉键盘 ISR，再改成 light sleep 需要的低电平唤醒
    gpio_intr_disable(key_int);
    const bool gpio_ok = gpio_wakeup_enable(key_int, GPIO_INTR_LOW_LEVEL) == ESP_OK &&
                         gpio_wakeup_enable(btn_a, GPIO_INTR_LOW_LEVEL) == ESP_OK &&
                         esp_sleep_enable_gpio_wakeup() == ESP_OK;
    const bool timer_ok =
        esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(ms) * 1000ULL) == ESP_OK;
    esp_err_t err = ESP_FAIL;
    if (gpio_ok && timer_ok) {
        err = esp_light_sleep_start();
    }
    gpio_wakeup_disable(btn_a);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
    // 先恢复边沿中断，再重新打开 ISR，避免 INT 仍为低时电平中断打爆
    restoreLs027KeyboardIrq();
    return gpio_ok && timer_ok && err == ESP_OK;
}

// 按间隔采样电池，返回显示内容是否变化
static bool sampleClockBattery() {
    const uint32_t now = millis();
    if (g_bat_sampled && now - g_bat_ms < LS027_BAT_MS) {
        return false;
    }
    g_bat_sampled = true;
    g_bat_ms = now;
    int mv = 0;
    int level = -1;
    readClockBatteryNow(mv, level);
    if (mv > 0) {
        // 小幅抖动做平滑，插拔充电器这类跳变直接跟随
        if (g_bat_mv > 0 && abs(mv - g_bat_mv) < 100) {
            mv = (g_bat_mv * 3 + mv + 2) / 4;
            level = constrain((mv - 3300) * 100 / 800, 0, 100);
        }
    }
    const bool changed = level != g_bat_level || (mv + 5) / 10 != (g_bat_mv + 5) / 10;
    g_bat_mv = mv;
    g_bat_level = level;
    return changed;
}

// 读取时间并把下一拍对齐到整秒
static void readClockText(char* text, const size_t text_len, char* date, const size_t date_len) {
    struct tm timeinfo{};
    const char* source = "none";
    uint32_t wait = LS027_CLOCK_MS;
    if (readLs027Time(timeinfo, source)) {
        if (strcmp(source, "NTP") == 0) {
            // 用同一次取样得到秒和毫秒，避免跨秒时多等一拍
            struct timeval tv{};
            gettimeofday(&tv, nullptr);
            localtime_r(&tv.tv_sec, &timeinfo);
            // 越过整秒几毫秒再读，避免读到同一秒
            wait = LS027_CLOCK_MS - static_cast<uint32_t>(tv.tv_usec / 1000) + 5;
        }
        snprintf(text, text_len, "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min,
                 timeinfo.tm_sec);
        snprintf(date, date_len, "%04d-%02d-%02d", timeinfo.tm_year + 1900,
                 timeinfo.tm_mon + 1, timeinfo.tm_mday);
    } else {
        snprintf(text, text_len, "--:--:--");
        snprintf(date, date_len, "NO TIME");
    }
    g_next_clock_ms = millis() + wait;
}

static void drawPxClock() {
    pollUsbPower();
    readClockText(g_clock_text, sizeof(g_clock_text), g_clock_date, sizeof(g_clock_date));
    const bool valid = g_clock_text[0] != '-';
    drawPixelTimePage("TIME", g_clock_text, g_clock_date,
                      valid ? nullptr : "set time in Time app", g_clock_dot);
    sampleClockBattery();
    ls027UiBattery(g_lcd, g_bat_level, g_bat_mv);
    drawClockUnplugStatus();
}

// 每秒一拍只重画变化的字符；返回 false 表示需要整页重画
static bool updatePxClock() {
    char text[sizeof(g_clock_text)];
    char date[sizeof(g_clock_date)];
    readClockText(text, sizeof(text), date, sizeof(date));
    if (strcmp(date, g_clock_date) != 0) {
        return false;
    }
    const int dot = g_clock_dot;
    const int pitch = dot + LS027_PX_GAP;
    const int x = (LS027_W - pixelTextWidth(text, dot)) / 2;
    const int y = pixelTextY(dot);
    for (int i = 0; text[i] != '\0'; ++i) {
        if (text[i] == g_clock_text[i]) {
            continue;
        }
        const int gx = x + i * LS027_CLASSIC_W * pitch;
        const char glyph[2] = {text[i], '\0'};
        g_lcd.fillRect(gx, y, 5 * pitch, LS027_CLASSIC_H * pitch, LS027_WHITE);
        drawPixelText(gx, y, glyph, dot);
        g_clock_text[i] = text[i];
    }
    if (sampleClockBattery()) {
        ls027UiBattery(g_lcd, g_bat_level, g_bat_mv);
    }
    if (pollUsbPower() || g_show_unplug) {
        char line[sizeof(g_unplug_line)];
        if (g_show_unplug) {
            formatUnplugLine(line, sizeof(line));
        } else {
            line[0] = '\0';
        }
        if (strcmp(line, g_unplug_line) != 0) {
            return false;
        }
    }
    return true;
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

static bool contentInverted() {
    return g_pattern == Ls027Pattern::Test ? g_test_invert : g_invert;
}

static bool panelInverted() {
    if (g_cleared && g_pattern == Ls027Pattern::Test) {
        return false;
    }
    return contentInverted() && !overlayVisible();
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

// 按当前状态重画外接屏：帮助 / 接线页优先，其次是内容页和临时提示
static void renderPanel() {
    syncClockPower();
    if (!g_ok) {
        return;
    }
    if (g_help_visible) {
        char mode[48];
        if (g_cleared) {
            snprintf(mode, sizeof(mode), "已清屏");
        } else if (g_pattern == Ls027Pattern::Test) {
            snprintf(mode, sizeof(mode), "测试图：%s", testName(g_test));
        } else if (g_pattern == Ls027Pattern::Fonts) {
            snprintf(mode, sizeof(mode), "字体：%s", ls027GfxFontName(g_font_index));
        } else {
            snprintf(mode, sizeof(mode), "%s", patternName(g_pattern));
        }
        const Ls027UiStatus status = {mode, g_status_msg, contentInverted(), g_refresh_count};
        ls027UiHelp(g_lcd, g_help_page, btnGoHintLabel(), status);
    } else if (g_view == Ls027View::Wire) {
        ls027UiWire(g_lcd, g_wire_page, btnGoHintLabel());
    } else if (g_cleared) {
        g_lcd.clearDisplayBuffer();
    } else {
        applyPattern();
        if (g_toast_visible) {
            ls027UiToast(g_lcd, g_toast_msg);
        }
    }
    refreshPanel();
}

// LS027 只有输入脚、没有 MISO，电气上无法探测是否接线。
// 这里只排除没有 EXT14 的初代 Cardputer（其 G5/G6 是键盘线）和驱动初始化失败。
static bool panelSupported() {
    return M5.getBoard() != m5::board_t::board_M5Cardputer;
}

static bool beginPanel() {
    if (!panelSupported()) {
        return false;
    }
    ensureLs027Spi();
    if (!g_begun) {
        if (!g_lcd.begin()) {
            g_ok = false;
            return false;
        }
        g_begun = true;
        // BusIO 可能把硬件 SPI 脚改回默认，重新绑定 EXT14
        ensureLs027Spi();
    }
    g_ok = true;
    g_sent_valid = false;
    setDispPin(true);
    return true;
}

// 仅在外接屏驱动无法启动时使用机身屏
static void drawHostFallback() {
    beginAppScreen("LS027");
    auto& d = M5Cardputer.Display;
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_WARN, BLACK);
    d.setCursor(APP_CONTENT_X, APP_CONTENT_INSET_Y + 4);
    d.print(panelSupported() ? "Panel init failed" : "Need Cardputer-ADV");
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(APP_CONTENT_X, APP_CONTENT_INSET_Y + 18);
    d.print(panelSupported() ? "No 12KB buffer, press r to retry" : "This board has no EXT14");
    d.setCursor(APP_CONTENT_X, APP_CONTENT_INSET_Y + 32);
    d.printf("%s back", btnGoHintLabel());
}

// 使用外接屏期间关闭机身彩屏
static void blankHostDisplay() {
    if (g_display_blanked) {
        return;
    }
    g_saved_brightness = M5Cardputer.Display.getBrightness();
    if (g_saved_brightness == 0) {
        g_saved_brightness = 30;
    }
    M5Cardputer.Display.setBrightness(0);
    M5Cardputer.Display.sleep();
    M5Cardputer.Display.waitDisplay();
    g_display_blanked = true;
}

static void wakeHostDisplay() {
    if (!g_display_blanked) {
        return;
    }
    M5Cardputer.Display.wakeup();
    M5Cardputer.Display.setBrightness(g_saved_brightness);
    g_display_blanked = false;
}

static void startPanel() {
    if (!beginPanel()) {
        drawHostFallback();
        return;
    }
    blankHostDisplay();
    g_view = Ls027View::Live;
    g_cleared = false;
    g_invert = false;
    g_toast_visible = false;
    setLs027Status("屏幕已开启");
    renderPanel();
}

static void openOverlay(const bool help) {
    g_toast_visible = false;
    if (help) {
        g_help_visible = true;
        g_help_page = 0;
    } else {
        g_view = Ls027View::Wire;
        g_wire_page = 0;
    }
    setDispPin(true);
    renderPanel();
}

static void cyclePattern(const Ls027Pattern pattern) {
    g_pattern = pattern;
    g_view = Ls027View::Live;
    g_cleared = false;
    g_invert = false;
    g_toast_visible = false;
    g_last_anim_ms = millis();
    setDispPin(true);
    if (pattern == Ls027Pattern::Test) {
        setTestStatus();
    } else {
        char msg[32];
        snprintf(msg, sizeof(msg), "打开%s", patternName(pattern));
        setLs027Status(msg);
    }
    renderPanel();
}

} // namespace

void enterLs027App() {
    leaveLs027App();
    g_app_open = true;
    g_help_visible = false;
    g_help_page = 0;
    g_view = Ls027View::Live;
    g_pattern = Ls027Pattern::PxClock;
    g_test = Ls027Test::Grid;
    g_test_invert = false;
    g_refresh_count = 0;
    g_bat_sampled = false;
    g_bat_mv = 0;
    g_bat_level = -1;
    startPanel();
}

void leaveLs027App() {
    wakeHostDisplay();
    g_help_visible = false;
    g_view = Ls027View::Live;
    g_toast_visible = false;
    g_app_open = false;
    syncClockPower();
    resetPxStopwatch();
    resetPxTimer();
    if (panelSupported()) {
        setDispPin(false);
        idleChipSelect();
    }
}

void updateLs027App() {
    if (!g_ok || !g_app_open) {
        return;
    }
    const uint32_t now = millis();
    const bool timer_expired = pollPxTimer();
    syncClockPower();
    if (clockActive()) {
        if (pollUsbPower()) {
            renderPanel();
            return;
        }
        if (static_cast<int32_t>(now - g_next_clock_ms) < 0) {
            return;
        }
        // 其它 App 或截图提示音留下的功放在这里关掉
        if (g_tm_beeps == 0 && M5Cardputer.Speaker.isRunning() &&
            !M5Cardputer.Speaker.isPlaying()) {
            releaseSpeakerQuiet();
        }
        // 每拍只写一次屏，VCOM 随这一拍翻转；提示到期也并入这一拍
        if (g_toast_visible && now - g_toast_start_ms >= LS027_TOAST_MS) {
            g_toast_visible = false;
            renderPanel();
        } else if (updatePxClock()) {
            refreshPanel();
        } else {
            renderPanel();
        }
        return;
    }
    if (g_toast_visible && now - g_toast_start_ms >= LS027_TOAST_MS) {
        g_toast_visible = false;
        renderPanel();
        return;
    }
    if (!g_cleared && !overlayVisible()) {
        if (isTestAnim()) {
            if (now - g_last_anim_ms >= LS027_ANIM_MS) {
                if (g_test == Ls027Test::Snow) {
                    stepSnow();
                    drawSnowFrame();
                } else {
                    stepFireworks();
                    drawFireworksFrame();
                }
                if (g_toast_visible) {
                    ls027UiToast(g_lcd, g_toast_msg);
                }
                refreshPanel();
                g_last_anim_ms = now;
            }
            return;
        }
        if (g_pattern == Ls027Pattern::PxStopwatch) {
            if (M5Cardputer.BtnA.wasPressed()) {
                togglePxStopwatch();
                setLs027Status(g_pxsw_running ? "开始计时" : "暂停计时");
                g_toast_visible = false;
                renderPanel();
            }
            if (g_pxsw_running) {
                drawPxStopwatchDigits();
                refreshPanel();
                return;
            }
        } else if (g_pattern == Ls027Pattern::PxTimer) {
            bool redraw = timer_expired;
            if (timer_expired) {
                setLs027Status("倒计时结束");
            }
            if (M5Cardputer.BtnA.wasPressed()) {
                togglePxTimer();
                setLs027Status(g_tm_phase == PxTimerPhase::Running  ? "开始倒计时"
                               : g_tm_phase == PxTimerPhase::Paused ? "暂停倒计时"
                                                                    : "设置倒计时");
                redraw = true;
            } else if (g_tm_phase == PxTimerPhase::Running &&
                       pxTimerDisplaySec() != g_tm_drawn_sec) {
                redraw = true;
            }
            if (redraw) {
                renderPanel();
                return;
            }
        }
    }
    if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
        if (g_help_visible && g_help_page == 1) {
            renderPanel();
        } else {
            refreshPanel();
        }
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
    if (!g_ok) {
        for (const char raw : status.word) {
            if (lowerKey(raw) == 'r') {
                startPanel();
                return;
            }
        }
        return;
    }
    if (g_help_visible) {
        for (const char raw : status.word) {
            if (lowerKey(raw) == 'h') {
                closeLs027Help();
                return;
            }
        }
        const int delta = getHelpNavDelta(status);
        if (delta != 0) {
            g_help_page = applyHelpPageDelta(g_help_page, LS027_UI_HELP_PAGES, delta);
            renderPanel();
        }
        return;
    }

    for (const char raw : status.word) {
        const char c = lowerKey(raw);
        if (c == 'h') {
            openOverlay(true);
            return;
        }
        if (c == 'w') {
            if (g_view == Ls027View::Wire) {
                g_view = Ls027View::Live;
                renderPanel();
            } else {
                openOverlay(false);
            }
            return;
        }
        if (c == 'r') {
            startPanel();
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
        if (c == 'c') {
            g_view = Ls027View::Live;
            g_toast_visible = false;
            g_cleared = true;
            g_invert = false;
            clearPanelWhite();
            ++g_refresh_count;
            g_last_vcom_ms = millis();
            setLs027Status("清屏");
            return;
        }
        if (g_view == Ls027View::Wire) {
            continue;
        }
        if (g_pattern == Ls027Pattern::PxClock &&
            (c == '-' || c == '_' || c == '=' || c == '+')) {
            const int step = (c == '=' || c == '+') ? 1 : -1;
            g_clock_dot = constrain(g_clock_dot + step, LS027_CLOCK_DOT_MIN, LS027_CLOCK_DOT_MAX);
            g_cleared = false;
            char msg[32];
            snprintf(msg, sizeof(msg), "字号 %d/%d", g_clock_dot, LS027_CLOCK_DOT_MAX);
            setLs027Status(msg);
            snprintf(msg, sizeof(msg), "SIZE %d/%d", g_clock_dot, LS027_CLOCK_DOT_MAX);
            showToast(msg);
            renderPanel();
            return;
        }
        if (c == 'x') {
            if (g_pattern == Ls027Pattern::PxStopwatch) {
                resetPxStopwatch();
            } else if (g_pattern == Ls027Pattern::PxTimer) {
                resetPxTimer();
            } else {
                continue;
            }
            g_cleared = false;
            setLs027Status("重置计时");
            renderPanel();
            return;
        }
        if (c == 'i') {
            if (g_pattern == Ls027Pattern::Test) {
                g_test_invert = !g_test_invert;
                g_cleared = false;
                setTestStatus();
                renderPanel();
            } else {
                g_invert = !g_invert;
                setLs027Status(g_invert ? "开启反色" : "关闭反色");
                refreshPanel();
            }
            return;
        }
        if (c == 'o') {
            setDispPin(!g_disp_on);
            setLs027Status(g_disp_on ? "开启显示" : "关闭显示");
            return;
        }
    }

    if (g_view == Ls027View::Wire) {
        const int delta = getHelpNavDelta(status);
        if (delta != 0) {
            g_wire_page = applyHelpPageDelta(g_wire_page, LS027_UI_WIRE_PAGES, delta);
            renderPanel();
        }
        return;
    }

    if (g_pattern == Ls027Pattern::PxTimer) {
        if (g_tm_phase != PxTimerPhase::Setup) {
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
        setLs027Status("调整倒计时");
        renderPanel();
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
        if (step != 0) {
            const int count = static_cast<int>(Ls027Test::Count);
            g_test = static_cast<Ls027Test>((static_cast<int>(g_test) + step + count) % count);
            g_cleared = false;
            g_last_anim_ms = millis();
            setTestStatus();
            renderPanel();
        }
        return;
    }

    const int delta = getHelpNavDelta(status);
    if (delta != 0 && g_pattern == Ls027Pattern::Fonts) {
        const int font_count = ls027GfxFontCount();
        g_font_index = (g_font_index + delta + font_count) % font_count;
        g_cleared = false;
        setLs027Status("切换字体");
        renderPanel();
    }
}

bool closeLs027Help() {
    if (!g_help_visible) {
        return false;
    }
    g_help_visible = false;
    renderPanel();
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
        renderPanel();
        return true;
    }
    return false;
}

bool isLs027DisplayBlanked() {
    return g_display_blanked;
}

bool idleLs027Clock() {
    if (!clockActive()) {
        return false;
    }
    const bool can_sleep = BTNGO_USE_KEYBOARD && g_tm_beeps == 0 &&
                           M5.getBoard() == m5::board_t::board_M5CardputerADV &&
                           !M5Cardputer.Speaker.isPlaying() && !M5Cardputer.Mic.isRunning() &&
                           !isCountdownAlarmRinging() && !usbHostConnected();
    if (!can_sleep) {
        delay(LS027_CLOCK_POLL_MS);
        return true;
    }
    // 每秒刷新之间的空档 light sleep；键盘 INT / 侧键可立刻唤醒
    do {
        const int32_t left = static_cast<int32_t>(g_next_clock_ms - millis());
        if (left <= 0) {
            break;
        }
        if (tca8418EventCount() != 0 || digitalRead(LS027_KEY_INT) == LOW) {
            kickLs027KeyboardIsr();
            break;
        }
        if (digitalRead(LS027_BTNA_PIN) == LOW) {
            delay(LS027_CLOCK_POLL_MS); // 侧键按住时避免空转
            break;
        }
        if (!clockLightSleepMs(static_cast<uint32_t>(left))) {
            delay(left < static_cast<int32_t>(LS027_CLOCK_POLL_MS)
                      ? static_cast<uint32_t>(left)
                      : LS027_CLOCK_POLL_MS);
        }
    } while (tca8418EventCount() == 0 && digitalRead(LS027_KEY_INT) != LOW &&
             digitalRead(LS027_BTNA_PIN) != LOW);
    if (tca8418EventCount() != 0 || digitalRead(LS027_KEY_INT) == LOW) {
        kickLs027KeyboardIsr();
    }
    return true;
}

bool isLs027StopwatchActive() {
    return g_app_open && g_ok && !g_cleared && g_pattern == Ls027Pattern::PxStopwatch &&
           g_pxsw_running && !overlayVisible();
}

bool readLs027ShotRow(const int y, uint8_t* rgb) {
    if (!g_app_open || !g_ok || g_lcd.getBuffer() == nullptr) {
        return false;
    }
    const uint8_t* row = g_lcd.getBuffer() + y * LS027_BPL;
    const bool inverted = panelInverted();
    for (int x = 0; x < LS027_W; ++x) {
        const bool white = (((row[x / 8] >> (x & 7)) & 1) != 0) != inverted;
        memset(rgb + x * 3, white ? 0xFF : 0x00, 3);
    }
    return true;
}

void showLs027ShotFeedback(const bool ok) {
    if (!g_app_open || !g_ok) {
        return;
    }
    uint8_t* buf = g_lcd.getBuffer();
    if (ok) {
        for (int i = 0; i < LS027_BUF_BYTES; ++i) {
            buf[i] = static_cast<uint8_t>(~buf[i]);
        }
        refreshPanel();
        delay(80);
        for (int i = 0; i < LS027_BUF_BYTES; ++i) {
            buf[i] = static_cast<uint8_t>(~buf[i]);
        }
        refreshPanel();
        return;
    }
    ls027UiToast(g_lcd, "SHOT FAILED");
    refreshPanel();
    delay(1100);
    renderPanel();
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
