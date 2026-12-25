#include "app_ls027.h"
#include "app_common.h"
#include "app_ex_i2c.h"
#include "app_header.h"
#include <Adafruit_SharpMem.h>
#include <SPI.h>
#include <cstdio>
#include <cstring>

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
static constexpr int LS027_HELP_LINES = 18;

enum class Ls027View : uint8_t {
    Live = 0,
    Wire,
};

enum class Ls027Pattern : uint8_t {
    Grid = 0,
    Checker,
    Bars,
    Invert,
    Count,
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
static char g_status_msg[32] = "not init";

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

static const char* patternName(const Ls027Pattern pattern) {
    switch (pattern) {
        case Ls027Pattern::Checker:
            return "CHECKER";
        case Ls027Pattern::Bars:
            return "BARS";
        case Ls027Pattern::Invert:
            return "INVERT";
        case Ls027Pattern::Grid:
        default:
            return "GRID";
    }
}

static void drawGridPattern() {
    g_lcd.clearDisplayBuffer();
    g_lcd.drawRect(0, 0, LS027_W, LS027_H, 0);
    g_lcd.drawRect(2, 2, LS027_W - 4, LS027_H - 4, 0);
    for (int16_t x = 20; x < static_cast<int16_t>(LS027_W); x += 20) {
        g_lcd.drawFastVLine(x, 0, LS027_H, 0);
    }
    for (int16_t y = 20; y < static_cast<int16_t>(LS027_H); y += 20) {
        g_lcd.drawFastHLine(0, y, LS027_W, 0);
    }
    g_lcd.fillRect(70, 78, 260, 84, 1);
    g_lcd.drawRect(70, 78, 260, 84, 0);
    g_lcd.setTextColor(0);
    g_lcd.setTextSize(3);
    g_lcd.setCursor(92, 92);
    g_lcd.print("LS027");
    g_lcd.setTextSize(2);
    g_lcd.setCursor(88, 128);
    g_lcd.print("400 x 240");
}

static void drawCheckerPattern() {
    g_lcd.clearDisplayBuffer();
    constexpr int cell = 16;
    for (int y = 0; y < LS027_H; y += cell) {
        for (int x = 0; x < LS027_W; x += cell) {
            if (((x / cell) + (y / cell)) & 1) {
                g_lcd.fillRect(x, y, cell, cell, 0);
            }
        }
    }
}

static void drawBarsPattern() {
    g_lcd.clearDisplayBuffer();
    for (int x = 0; x < LS027_W; x += 16) {
        if ((x / 16) & 1) {
            g_lcd.fillRect(x, 0, 16, LS027_H, 0);
        }
    }
    g_lcd.fillRect(0, 100, LS027_W, 40, 1);
    g_lcd.setTextColor(0);
    g_lcd.setTextSize(3);
    g_lcd.setCursor(70, 108);
    g_lcd.print("MEMORY LCD");
}

static void drawInvertPattern() {
    drawGridPattern();
    uint8_t* buf = g_lcd.getBuffer();
    if (buf == nullptr) {
        return;
    }
    const int nbytes = (LS027_W * LS027_H) / 8;
    for (int i = 0; i < nbytes; ++i) {
        buf[i] = static_cast<uint8_t>(~buf[i]);
    }
}

static void applyPattern() {
    switch (g_pattern) {
        case Ls027Pattern::Checker:
            drawCheckerPattern();
            break;
        case Ls027Pattern::Bars:
            drawBarsPattern();
            break;
        case Ls027Pattern::Invert:
            drawInvertPattern();
            break;
        case Ls027Pattern::Grid:
        default:
            drawGridPattern();
            break;
    }
}

static void refreshPanel() {
    if (!g_ok) {
        return;
    }
    ensureLs027Spi();
    g_lcd.refresh();
    idleChipSelect();
    ++g_refresh_count;
    g_last_vcom_ms = millis();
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
    lines[n++] = appHelpText("VDD/VDDA = #6 5VOUT");
    lines[n++] = appHelpLabelText("SCS", APP_COLOR_LABEL, " G5 EXT #13, active HIGH");
    lines[n++] = appHelpLabelText("DISP", APP_COLOR_LABEL, " G6 EXT #5, drive HIGH");
    lines[n++] = appHelpKey('r', "redraw / re-init panel");
    lines[n++] = appHelpKey('w', "pin map");
    lines[n++] = appHelpKey('1', "grid test pattern");
    lines[n++] = appHelpKey('2', "checkerboard");
    lines[n++] = appHelpKey('3', "vertical bars");
    lines[n++] = appHelpKey('4', "invert grid");
    lines[n++] = appHelpKey('c', "clear to white");
    lines[n++] = appHelpKey('i', "invert framebuffer");
    lines[n++] = appHelpKey('o', "DISP on / off");
    lines[n++] = appHelpText("SPI 2 MHz, LSB first, Mode 0");
    lines[n++] = appHelpText("VCOM toggled every refresh");
    lines[n++] = appHelpText("EXTMODE / EXTCOMIN to GND");
    lines[n++] = appHelpText("No backlight; use ambient light");
    (void)n;
}

static void drawLs027Help() {
    AppHelpLine lines[LS027_HELP_LINES];
    fillHelpLines(lines);
    drawAppHelpLines("LS027", lines, LS027_HELP_LINES, g_help_page);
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
    snprintf(vcom_buf, sizeof(vcom_buf), "%u", static_cast<unsigned>(g_refresh_count));
    drawInfoLine(x, y, "VCOM", vcom_buf);
    drawInfoLine(x, y, "Stat", g_status_msg);
}

static void drawWirePage() {
    beginAppScreen("LS027");
    auto& d = M5Cardputer.Display;
    int y = APP_CONTENT_INSET_Y;
    const int x = APP_CONTENT_X;
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_HINT, BLACK);

    const char* rows[] = {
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
        setLs027Status("pattern");
    }
    drawLs027Screen();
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
    setDispPin(false);
    idleChipSelect();
}

void updateLs027App() {
    if (!g_ok || !g_app_open) {
        return;
    }
    const uint32_t now = millis();
    if (now - g_last_vcom_ms >= LS027_VCOM_MS) {
        refreshPanel();
        if (!g_help_visible && g_view == Ls027View::Live) {
            drawLivePage();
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
            cyclePattern(Ls027Pattern::Checker);
            return;
        }
        if (c == '3') {
            cyclePattern(Ls027Pattern::Bars);
            return;
        }
        if (c == '4') {
            cyclePattern(Ls027Pattern::Invert);
            return;
        }
        if (c == 'c') {
            if (g_ok) {
                g_lcd.clearDisplay();
                idleChipSelect();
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

void getLs027ShotFeature(char* out, const size_t out_len) {
    if (out == nullptr || out_len == 0) {
        return;
    }
    const char* feature = "live";
    if (g_help_visible) {
        feature = "help";
    } else if (g_view == Ls027View::Wire) {
        feature = "wire";
    }
    strncpy(out, feature, out_len - 1);
    out[out_len - 1] = '\0';
}
