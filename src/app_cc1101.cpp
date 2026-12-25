#include "app_cc1101.h"
#include "app_common.h"
#include "app_header.h"
#include <Preferences.h>
#include <RadioLib.h>
#include <SPI.h>
#include <cstdio>
#include <cstring>

namespace {

// Cardputer EXT14 SPI（与 microSD 同总线，CS 独立）
// 接线：模块 8 针序号 ↔ 背面 EXT 2.54-14P 针号（官方 Cap-Bus 编号）
static constexpr int CC1101_SCK = 40;  // EXT #7
static constexpr int CC1101_MISO = 39; // EXT #11
static constexpr int CC1101_MOSI = 14; // EXT #9
static constexpr int CC1101_CS = 13;   // EXT #12 G13
static constexpr int CC1101_GDO0 = 15; // EXT #14 G15，RX/TX 完成中断
static constexpr int CC1101_GDO2 = 5;  // EXT #13 G5，可选
static constexpr int CC1101_SD_CS = 12;

static constexpr float CC1101_FREQ_MIN = 387.0f;
static constexpr float CC1101_FREQ_MAX = 464.0f;
static constexpr float CC1101_FREQ_STEP = 0.25f;
static constexpr float CC1101_FREQ_DEFAULT = 433.92f;
static constexpr int CC1101_PKT_MAX = 32; // 该模块单包 1–32 字节
static constexpr int CC1101_LOG_MAX = 16;
static constexpr int CC1101_LOG_VISIBLE = 6;
static constexpr int CC1101_SEND_MAX = 32;

static constexpr int8_t CC1101_PWR_STEPS[] = {-30, -20, -15, -10, 0, 5, 7, 10};
static constexpr int CC1101_PWR_COUNT =
    static_cast<int>(sizeof(CC1101_PWR_STEPS) / sizeof(CC1101_PWR_STEPS[0]));
static constexpr float CC1101_RATE_STEPS[] = {1.2f, 2.4f, 4.8f, 9.6f, 19.2f};
static constexpr int CC1101_RATE_COUNT =
    static_cast<int>(sizeof(CC1101_RATE_STEPS) / sizeof(CC1101_RATE_STEPS[0]));

static constexpr const char* CC1101_PREFS_NS = "cc1101";

enum class Cc1101View : uint8_t {
    Wire = 0,
    Live,
    Send,
    Log,
    Config,
};

enum class Cc1101CfgRow : uint8_t {
    Freq = 0,
    Power,
    Rate,
    White,
    Count,
};

struct Cc1101LogItem {
    char text[CC1101_PKT_MAX + 1];
    float rssi;
    uint8_t lqi;
    uint8_t len;
    bool tx;
};

static SPIClass g_cc1101_spi(FSPI);
static SPISettings g_cc1101_spi_settings(2000000, MSBFIRST, SPI_MODE0);
static CC1101 g_radio =
    new Module(CC1101_CS, CC1101_GDO0, RADIOLIB_NC, CC1101_GDO2, g_cc1101_spi, g_cc1101_spi_settings);

static bool g_spi_ready = false;
static bool g_chip_ok = false;
static bool g_help_visible = false;
static bool g_listening = false;
static bool g_listen_wanted = true;
static bool g_whitening = true;
static int g_help_page = 0;
static int g_wire_page = 0;
static Cc1101View g_view = Cc1101View::Wire;
static float g_freq_mhz = CC1101_FREQ_DEFAULT;
static int g_pwr_idx = CC1101_PWR_COUNT - 1; // 10 dBm
static int g_rate_idx = 2;                   // 4.8 kbps
static int g_cfg_row = 0;
static float g_rssi_dbm = 0.0f;
static uint8_t g_lqi = 0;
static uint8_t g_chip_ver = 0;
static uint16_t g_tx_count = 0;
static uint16_t g_rx_count = 0;
static char g_status_msg[40] = "not init";
static char g_last_rx[CC1101_PKT_MAX + 1] = "--";
static char g_send_buf[CC1101_SEND_MAX + 1] = "";
static int g_send_len = 0;
static Cc1101LogItem g_log[CC1101_LOG_MAX];
static int g_log_count = 0;
static int g_log_scroll = 0;
static uint32_t g_last_draw_ms = 0;
static uint8_t g_ping_seq = 0;

static float currentRateKbps() {
    return CC1101_RATE_STEPS[g_rate_idx];
}

static int8_t currentPowerDbm() {
    return CC1101_PWR_STEPS[g_pwr_idx];
}

static void setCc1101Status(const char* msg) {
    strncpy(g_status_msg, msg, sizeof(g_status_msg) - 1);
    g_status_msg[sizeof(g_status_msg) - 1] = '\0';
}

static void holdSdCsHigh() {
    pinMode(CC1101_SD_CS, OUTPUT);
    digitalWrite(CC1101_SD_CS, HIGH);
}

static void ensureCc1101Spi() {
    holdSdCsHigh();
    if (g_spi_ready) {
        return;
    }
    g_cc1101_spi.begin(CC1101_SCK, CC1101_MISO, CC1101_MOSI, CC1101_CS);
    g_spi_ready = true;
}

static void stopCc1101Radio() {
    g_listening = false;
    if (g_chip_ok) {
        g_radio.standby();
    }
}

static float rateDeviationKhz(const float br) {
    if (br <= 2.4f) {
        return 5.0f;
    }
    if (br <= 4.8f) {
        return 5.0f;
    }
    if (br <= 9.6f) {
        return 10.0f;
    }
    return 20.0f;
}

static float rateBandwidthKhz(const float br) {
    if (br <= 4.8f) {
        return 58.0f;
    }
    if (br <= 9.6f) {
        return 102.0f;
    }
    return 162.0f;
}

static void loadCc1101Prefs() {
    Preferences prefs;
    if (!prefs.begin(CC1101_PREFS_NS, true)) {
        return;
    }
    g_freq_mhz = prefs.getFloat("freq", CC1101_FREQ_DEFAULT);
    if (g_freq_mhz < CC1101_FREQ_MIN) {
        g_freq_mhz = CC1101_FREQ_MIN;
    }
    if (g_freq_mhz > CC1101_FREQ_MAX) {
        g_freq_mhz = CC1101_FREQ_MAX;
    }
    const int pwr = prefs.getChar("pwr", 10);
    g_pwr_idx = CC1101_PWR_COUNT - 1;
    for (int i = 0; i < CC1101_PWR_COUNT; ++i) {
        if (CC1101_PWR_STEPS[i] == pwr) {
            g_pwr_idx = i;
            break;
        }
    }
    const float rate = prefs.getFloat("rate", 4.8f);
    g_rate_idx = 2;
    for (int i = 0; i < CC1101_RATE_COUNT; ++i) {
        if (CC1101_RATE_STEPS[i] == rate) {
            g_rate_idx = i;
            break;
        }
    }
    g_whitening = prefs.getBool("white", true);
    prefs.end();
}

static void saveCc1101Prefs() {
    Preferences prefs;
    if (!prefs.begin(CC1101_PREFS_NS, false)) {
        return;
    }
    prefs.putFloat("freq", g_freq_mhz);
    prefs.putChar("pwr", currentPowerDbm());
    prefs.putFloat("rate", currentRateKbps());
    prefs.putBool("white", g_whitening);
    prefs.end();
}

static bool applyRadioConfig() {
    if (!g_chip_ok) {
        return false;
    }
    const float br = currentRateKbps();
    int16_t state = g_radio.setFrequency(g_freq_mhz);
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.setBitRate(br);
    }
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.setFrequencyDeviation(rateDeviationKhz(br));
    }
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.setRxBandwidth(rateBandwidthKhz(br));
    }
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.setOutputPower(currentPowerDbm());
    }
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.setEncoding(g_whitening ? RADIOLIB_ENCODING_WHITENING
                                                : RADIOLIB_ENCODING_NRZ);
    }
    if (state == RADIOLIB_ERR_NONE) {
        state = g_radio.variablePacketLengthMode(CC1101_PKT_MAX);
    }
    if (state != RADIOLIB_ERR_NONE) {
        snprintf(g_status_msg, sizeof(g_status_msg), "cfg err %d", state);
        return false;
    }
    return true;
}

static bool startListenIfWanted() {
    if (!g_chip_ok || !g_listen_wanted) {
        g_listening = false;
        return false;
    }
    const int state = g_radio.startReceive();
    if (state != RADIOLIB_ERR_NONE) {
        g_listening = false;
        snprintf(g_status_msg, sizeof(g_status_msg), "rx start %d", state);
        return false;
    }
    g_listening = true;
    setCc1101Status("listening");
    return true;
}

static bool initCc1101Chip() {
    ensureCc1101Spi();
    stopCc1101Radio();
    g_chip_ok = false;
    g_rssi_dbm = 0.0f;
    g_lqi = 0;
    g_chip_ver = 0;
    strncpy(g_last_rx, "--", sizeof(g_last_rx));

    const float br = currentRateKbps();
    const int state =
        g_radio.begin(g_freq_mhz, br, rateDeviationKhz(br), rateBandwidthKhz(br),
                      currentPowerDbm(), 32);
    if (state != RADIOLIB_ERR_NONE) {
        snprintf(g_status_msg, sizeof(g_status_msg), "init err %d", state);
        return false;
    }
    g_chip_ok = true;
    const int16_t ver = g_radio.getChipVersion();
    if (ver > 0) {
        g_chip_ver = static_cast<uint8_t>(ver);
    }
    if (!applyRadioConfig()) {
        g_chip_ok = false;
        return false;
    }
    setCc1101Status("ready");
    startListenIfWanted();
    return true;
}

static void formatPayload(const uint8_t* data, const size_t len, char* out, const size_t out_len) {
    if (out == nullptr || out_len == 0) {
        return;
    }
    if (data == nullptr || len == 0) {
        strncpy(out, "(empty)", out_len - 1);
        out[out_len - 1] = '\0';
        return;
    }
    bool printable = true;
    for (size_t i = 0; i < len; ++i) {
        if (data[i] < 32 || data[i] > 126) {
            printable = false;
            break;
        }
    }
    if (printable) {
        const size_t n = len < out_len - 1 ? len : out_len - 1;
        memcpy(out, data, n);
        out[n] = '\0';
        return;
    }
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 2 < out_len; ++i) {
        snprintf(out + pos, out_len - pos, "%02X", data[i]);
        pos += 2;
    }
    out[pos] = '\0';
}

static void pushLog(const bool tx, const char* text, const float rssi, const uint8_t lqi,
                    const uint8_t len) {
    if (g_log_count < CC1101_LOG_MAX) {
        ++g_log_count;
    }
    for (int i = g_log_count - 1; i > 0; --i) {
        g_log[i] = g_log[i - 1];
    }
    strncpy(g_log[0].text, text != nullptr ? text : "", sizeof(g_log[0].text) - 1);
    g_log[0].text[sizeof(g_log[0].text) - 1] = '\0';
    g_log[0].rssi = rssi;
    g_log[0].lqi = lqi;
    g_log[0].len = len;
    g_log[0].tx = tx;
    g_log_scroll = 0;
}

static void pollCc1101Rx() {
    if (!g_chip_ok || !g_listening) {
        return;
    }
    if (!g_radio.available()) {
        return;
    }
    uint8_t buf[CC1101_PKT_MAX + 1];
    const size_t pkt_len = g_radio.getPacketLength();
    const size_t want = pkt_len > CC1101_PKT_MAX ? CC1101_PKT_MAX : pkt_len;
    const int state = g_radio.readData(buf, want);
    buf[want] = '\0';
    g_rssi_dbm = g_radio.getRSSI();
    g_lqi = g_radio.getLQI();
    if (state == RADIOLIB_ERR_NONE) {
        formatPayload(buf, want, g_last_rx, sizeof(g_last_rx));
        ++g_rx_count;
        pushLog(false, g_last_rx, g_rssi_dbm, g_lqi, static_cast<uint8_t>(want));
        setCc1101Status("rx ok");
    } else {
        snprintf(g_status_msg, sizeof(g_status_msg), "rx err %d", state);
    }
    startListenIfWanted();
}

static bool sendPayload(const uint8_t* data, const size_t len, const char* shown) {
    if (!g_chip_ok) {
        setCc1101Status("no chip");
        return false;
    }
    if (data == nullptr || len == 0 || len > CC1101_PKT_MAX) {
        setCc1101Status("bad len");
        return false;
    }
    stopCc1101Radio();
    const int state = g_radio.transmit(data, len);
    if (state == RADIOLIB_ERR_NONE) {
        ++g_tx_count;
        pushLog(true, shown, 0.0f, 0, static_cast<uint8_t>(len));
        snprintf(g_status_msg, sizeof(g_status_msg), "tx %s", shown);
    } else {
        snprintf(g_status_msg, sizeof(g_status_msg), "tx err %d", state);
    }
    startListenIfWanted();
    return state == RADIOLIB_ERR_NONE;
}

static void sendCc1101Ping() {
    char payload[16];
    ++g_ping_seq;
    snprintf(payload, sizeof(payload), "CP-%u", static_cast<unsigned>(g_ping_seq));
    sendPayload(reinterpret_cast<const uint8_t*>(payload), strlen(payload), payload);
}

static void sendTypedPacket() {
    if (g_send_len <= 0) {
        setCc1101Status("empty");
        return;
    }
    sendPayload(reinterpret_cast<const uint8_t*>(g_send_buf),
                static_cast<size_t>(g_send_len), g_send_buf);
}

static constexpr int CC_PIN_CELL = 16;
static constexpr int CC_PIN_SOCK = 8;
static constexpr int CC_PIN_FONT_H = 8;
static constexpr int CC_PIN_LEAD_CLEAR = 12;
static constexpr int CC_PIN_LEAD_STUB = 4;
static constexpr int CC_PIN_LABEL_GAP = 6;
static constexpr int CC_PIN_LEAD_GAP = 3;
static constexpr int CC_PAD_GAP = 2;
static constexpr int CC_SCREEN_W = 240;
static constexpr uint16_t CC_COLOR_PAD_MUTED = 0x8410;
static constexpr int CC1101_WIRE_PAGES = 3;

static void drawCcPinPad(const int px, const int py, const uint16_t color) {
    auto& d = M5Cardputer.Display;
    constexpr int off = (CC_PIN_CELL - CC_PIN_SOCK) / 2;
    d.drawRect(px, py, CC_PIN_CELL, CC_PIN_CELL, color);
    d.fillRect(px + off, py + off, CC_PIN_SOCK, CC_PIN_SOCK, color);
}

static void drawCcPinLead(const int pad_x, const int pad_y, const int label_x, const int label_y,
                          const uint16_t color) {
    auto& d = M5Cardputer.Display;
    const int dx = label_x - pad_x;
    const int dy = label_y - pad_y;
    if (dx == 0 && dy == 0) {
        return;
    }
    int stub_x = pad_x;
    int stub_y = pad_y;
    if (abs(dy) >= abs(dx)) {
        stub_y += (dy > 0) ? CC_PIN_LEAD_STUB : -CC_PIN_LEAD_STUB;
    } else {
        stub_x += (dx > 0) ? CC_PIN_LEAD_STUB : -CC_PIN_LEAD_STUB;
    }
    int end_x = label_x;
    int end_y = label_y;
    if (abs(dy) >= abs(dx)) {
        end_y -= (dy > 0) ? CC_PIN_LEAD_GAP : -CC_PIN_LEAD_GAP;
    } else {
        end_x -= (dx > 0) ? CC_PIN_LEAD_GAP : -CC_PIN_LEAD_GAP;
    }
    d.drawLine(pad_x, pad_y, stub_x, stub_y, color);
    d.drawLine(stub_x, stub_y, end_x, end_y, color);
}

static void beginCcWireScreen() {
    clearAppHeaderStatusRefresh();
    M5Cardputer.Display.fillScreen(BLACK);
}

static void drawWireFooter(const char* next_label) {
    auto& d = M5Cardputer.Display;
    const int hint_y = 135 - 12;
    int cx = APP_HELP_EDGE;
    cx += drawArrowBadge(cx, hint_y, 1);
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(cx, hint_y);
    d.print(next_label);
    char page[8];
    snprintf(page, sizeof(page), "%d/%d", g_wire_page + 1, CC1101_WIRE_PAGES);
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(168, hint_y);
    d.print(page);
}

static void drawWirePowerPage() {
    auto& d = M5Cardputer.Display;
    beginCcWireScreen();
    d.setTextSize(1);
    d.setTextColor(g_chip_ok ? APP_COLOR_LABEL : APP_COLOR_ERROR, BLACK);
    d.setCursor(APP_HELP_EDGE, APP_HELP_EDGE);
    d.print(g_chip_ok ? "CC1101 WIRE" : "NOT FOUND");
    d.setTextColor(APP_COLOR_ERROR, BLACK);
    d.setCursor(128, APP_HELP_EDGE);
    d.print("3.3V ONLY");

    d.setTextColor(APP_COLOR_WARN, BLACK);
    d.setCursor(APP_HELP_EDGE, 18);
    d.print("Need extra 5V->3.3V buck");

    // 电源路径：#6 5VOUT -> BUCK -> 3.3V -> 模块脚2；#4 GND -> 模块脚1
    constexpr int pad_y = 40;
    constexpr int buck_x = 78;
    constexpr int buck_w = 52;
    constexpr int buck_h = 28;
    const uint16_t c5 = APP_COLOR_WARN;
    const uint16_t c33 = APP_COLOR_ERROR;
    const uint16_t cgnd = WHITE;

    drawCcPinPad(8, pad_y, c5);
    d.setTextColor(c5, BLACK);
    d.setCursor(6, pad_y + CC_PIN_CELL + 3);
    d.print("#6 5VOUT");

    d.drawLine(24, pad_y + 8, buck_x, pad_y + 8, c5);
    d.drawRoundRect(buck_x, pad_y - 6, buck_w, buck_h, 3, APP_COLOR_LABEL);
    d.setTextColor(APP_COLOR_LABEL, BLACK);
    d.setCursor(buck_x + 12, pad_y + 4);
    d.print("BUCK");

    d.drawLine(buck_x + buck_w, pad_y + 8, 156, pad_y + 8, c33);
    drawCcPinPad(156, pad_y, c33);
    d.setTextColor(c33, BLACK);
    d.setCursor(150, pad_y + CC_PIN_CELL + 3);
    d.print("3.3V");

    d.drawLine(172, pad_y + 8, 196, pad_y + 8, c33);
    drawCcPinPad(196, pad_y, c33);
    d.setTextColor(c33, BLACK);
    d.setCursor(188, pad_y + CC_PIN_CELL + 3);
    d.print("2 VCC");

    drawCcPinPad(8, 86, cgnd);
    d.setTextColor(cgnd, BLACK);
    d.setCursor(6, 105);
    d.print("#4 GND");
    d.drawLine(24, 94, 196, 94, cgnd);
    drawCcPinPad(196, 86, cgnd);
    d.setTextColor(cgnd, BLACK);
    d.setCursor(188, 105);
    d.print("1 GND");

    d.setTextColor(APP_COLOR_ERROR, BLACK);
    d.setCursor(40, 78);
    d.print("NEVER 5V to VCC");

    drawWireFooter("ext14");
}

static uint16_t ccExtPinColor(const char* name) {
    if (strcmp(name, "5VIN") == 0) {
        return APP_COLOR_ERROR;
    }
    if (strcmp(name, "5VOUT") == 0) {
        return APP_COLOR_WARN;
    }
    if (strcmp(name, "GND") == 0) {
        return WHITE;
    }
    if (strcmp(name, "G5") == 0) {
        return APP_COLOR_WARN; // 可选 GDO2
    }
    if (strcmp(name, "G13") == 0 || strcmp(name, "G15") == 0 || strcmp(name, "G40") == 0 ||
        strcmp(name, "G14") == 0 || strcmp(name, "G39") == 0) {
        return APP_COLOR_OK;
    }
    return CC_COLOR_PAD_MUTED;
}

static const char* ccExtPinLabel(const char* name) {
    if (strcmp(name, "GND") == 0) {
        return "1GND";
    }
    if (strcmp(name, "5VOUT") == 0) {
        return "BUCK";
    }
    if (strcmp(name, "G15") == 0) {
        return "3GDO0";
    }
    if (strcmp(name, "G13") == 0) {
        return "4CSN";
    }
    if (strcmp(name, "G40") == 0) {
        return "5SCK";
    }
    if (strcmp(name, "G14") == 0) {
        return "6MOSI";
    }
    if (strcmp(name, "G39") == 0) {
        return "7MISO";
    }
    if (strcmp(name, "G5") == 0) {
        return "8GDO2";
    }
    if (strcmp(name, "5VIN") == 0) {
        return "NO";
    }
    return name;
}

static void drawWireExt14Page() {
    auto& d = M5Cardputer.Display;
    beginCcWireScreen();
    constexpr int cols = 7;
    // 与 I2C 扫描页同一套 EXT14 朝向：上排偶数针，下排奇数针，画面左右对调
    static constexpr const char* kTop[cols] = {"5VIN", "GND", "5VOUT", "SDA", "SCL", "G13", "G15"};
    static constexpr const char* kBot[cols] = {"G3", "G4", "G6", "G40", "G14", "G39", "G5"};

    d.setTextSize(1);
    d.setTextColor(APP_COLOR_LABEL, BLACK);
    d.setCursor(APP_HELP_EDGE, APP_HELP_EDGE);
    d.print("EXT14");
    d.setTextColor(APP_COLOR_ERROR, BLACK);
    d.setCursor(70, APP_HELP_EDGE);
    d.print("3.3V via BUCK");

    const int stride = CC_PIN_CELL + CC_PAD_GAP;
    const int grid_w = cols * CC_PIN_CELL + (cols - 1) * CC_PAD_GAP;
    const int x = (CC_SCREEN_W - grid_w) / 2;

    struct PinLabel {
        int pad_cx;
        int text_x;
        int tw;
        const char* text;
        uint16_t color;
    };
    PinLabel top_lbl[cols]{};
    PinLabel bot_lbl[cols]{};

    for (int i = 0; i < cols; ++i) {
        const int pad_cx = x + (cols - 1 - i) * stride + CC_PIN_CELL / 2;
        top_lbl[i].pad_cx = pad_cx;
        top_lbl[i].text = ccExtPinLabel(kTop[i]);
        top_lbl[i].tw = d.textWidth(top_lbl[i].text);
        top_lbl[i].color = ccExtPinColor(kTop[i]);
        bot_lbl[i].pad_cx = pad_cx;
        bot_lbl[i].text = ccExtPinLabel(kBot[i]);
        bot_lbl[i].tw = d.textWidth(bot_lbl[i].text);
        bot_lbl[i].color = ccExtPinColor(kBot[i]);
    }

    auto packRow = [&](PinLabel* lbls) {
        int total = 0;
        for (int i = 0; i < cols; ++i) {
            total += lbls[i].tw + CC_PIN_LABEL_GAP;
        }
        total -= CC_PIN_LABEL_GAP;
        int cursor = x + (grid_w - total) / 2;
        if (cursor < 0) {
            cursor = 0;
        }
        if (cursor + total > CC_SCREEN_W - 1) {
            cursor = CC_SCREEN_W - 1 - total;
            if (cursor < 0) {
                cursor = 0;
            }
        }
        for (int vis = 0; vis < cols; ++vis) {
            const int i = cols - 1 - vis;
            lbls[i].text_x = cursor;
            cursor += lbls[i].tw + CC_PIN_LABEL_GAP;
        }
    };
    packRow(top_lbl);
    packRow(bot_lbl);

    const int top_text_y = 20;
    const int top_pad_y = top_text_y + CC_PIN_FONT_H + CC_PIN_LEAD_CLEAR;
    const int bot_pad_y = top_pad_y + CC_PIN_CELL + CC_PAD_GAP;
    const int bot_text_y = bot_pad_y + CC_PIN_CELL + CC_PIN_LEAD_CLEAR;

    for (int i = 0; i < cols; ++i) {
        const int px = x + (cols - 1 - i) * stride;
        const int top_lcx = top_lbl[i].text_x + top_lbl[i].tw / 2;
        const int bot_lcx = bot_lbl[i].text_x + bot_lbl[i].tw / 2;

        drawCcPinLead(top_lbl[i].pad_cx, top_pad_y, top_lcx, top_text_y + CC_PIN_FONT_H,
                      top_lbl[i].color);
        drawCcPinPad(px, top_pad_y, top_lbl[i].color);
        drawCcPinPad(px, bot_pad_y, bot_lbl[i].color);
        drawCcPinLead(bot_lbl[i].pad_cx, bot_pad_y + CC_PIN_CELL - 1, bot_lcx, bot_text_y,
                      bot_lbl[i].color);

        d.setTextColor(top_lbl[i].color, BLACK);
        d.setCursor(top_lbl[i].text_x, top_text_y);
        d.print(top_lbl[i].text);
        d.setTextColor(bot_lbl[i].color, BLACK);
        d.setCursor(bot_lbl[i].text_x, bot_text_y);
        d.print(bot_lbl[i].text);
    }

    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(APP_HELP_EDGE, bot_text_y + 12);
    d.print("green=SPI  yellow=opt/buck");

    drawWireFooter("module");
}

static void drawWireModulePage() {
    auto& d = M5Cardputer.Display;
    beginCcWireScreen();
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_LABEL, BLACK);
    d.setCursor(APP_HELP_EDGE, APP_HELP_EDGE);
    d.print("CC1101 MODULE");
    d.setTextColor(APP_COLOR_ERROR, BLACK);
    d.setCursor(128, APP_HELP_EDGE);
    d.print("3.3V ONLY");

    struct ModPin {
        const char* num;
        const char* name;
        const char* dest;
        uint16_t color;
    };
    static constexpr ModPin kPins[8] = {
        {"1", "GND", "#4", WHITE},
        {"2", "VCC", "3V3", APP_COLOR_ERROR},
        {"3", "GDO0", "#14", APP_COLOR_OK},
        {"4", "CSN", "#12", APP_COLOR_OK},
        {"5", "SCK", "#7", APP_COLOR_OK},
        {"6", "MOSI", "#9", APP_COLOR_OK},
        {"7", "MISO", "#11", APP_COLOR_OK},
        {"8", "GDO2", "#13", APP_COLOR_WARN},
    };

    constexpr int cols = 8;
    const int stride = CC_PIN_CELL + 10;
    const int grid_w = cols * CC_PIN_CELL + (cols - 1) * 10;
    const int x0 = (CC_SCREEN_W - grid_w) / 2;
    const int pad_y = 36;

    d.drawRoundRect(x0 - 6, pad_y - 8, grid_w + 12, 78, 4, APP_COLOR_MUTED);

    for (int i = 0; i < cols; ++i) {
        const int px = x0 + i * stride;
        const int cx = px + CC_PIN_CELL / 2;
        drawCcPinPad(px, pad_y, kPins[i].color);
        d.setTextColor(kPins[i].color, BLACK);
        const int nw = d.textWidth(kPins[i].num);
        d.setCursor(cx - nw / 2, pad_y + CC_PIN_CELL + 4);
        d.print(kPins[i].num);
        const int name_w = d.textWidth(kPins[i].name);
        d.setCursor(cx - name_w / 2, pad_y + CC_PIN_CELL + 14);
        d.print(kPins[i].name);
        const int dest_w = d.textWidth(kPins[i].dest);
        d.setCursor(cx - dest_w / 2, pad_y + CC_PIN_CELL + 24);
        d.print(kPins[i].dest);
    }

    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(APP_HELP_EDGE, 118);
    d.print("2 VCC = buck 3.3V, not 5V");

    drawWireFooter("power");
}

static void drawWirePage() {
    if (g_wire_page <= 0) {
        drawWirePowerPage();
    } else if (g_wire_page == 1) {
        drawWireExt14Page();
    } else {
        drawWireModulePage();
    }
}

static void drawLivePage() {
    beginAppScreen("CC1101");
    int y = APP_CONTENT_INSET_Y;
    const int x = APP_CONTENT_X;

    char chip_buf[20];
    if (g_chip_ok) {
        snprintf(chip_buf, sizeof(chip_buf), "OK v%02X", g_chip_ver);
    } else {
        strncpy(chip_buf, "NOT FOUND", sizeof(chip_buf));
    }
    drawInfoLine(x, y, "Chip", chip_buf);

    char freq_buf[16];
    snprintf(freq_buf, sizeof(freq_buf), "%.2f MHz", g_freq_mhz);
    drawInfoLine(x, y, "Freq", freq_buf);

    char rf_buf[28];
    snprintf(rf_buf, sizeof(rf_buf), "%.1fk  %ddBm", currentRateKbps(),
             static_cast<int>(currentPowerDbm()));
    drawInfoLine(x, y, "RF", rf_buf);

    char rssi_buf[20];
    if (g_rx_count > 0) {
        snprintf(rssi_buf, sizeof(rssi_buf), "%.0fdBm L%u", g_rssi_dbm,
                 static_cast<unsigned>(g_lqi));
    } else {
        strncpy(rssi_buf, "--", sizeof(rssi_buf));
    }
    drawInfoLine(x, y, "RSSI", rssi_buf);

    char cnt_buf[20];
    snprintf(cnt_buf, sizeof(cnt_buf), "TX %u  RX %u", static_cast<unsigned>(g_tx_count),
             static_cast<unsigned>(g_rx_count));
    drawInfoLine(x, y, "Pkt", cnt_buf);
    drawInfoLine(x, y, "Last", g_last_rx);
    drawInfoLine(x, y, "Stat", g_listening ? "listening" : g_status_msg);
}

static void drawSendPage() {
    auto& d = M5Cardputer.Display;
    beginAppScreen("CC1101");
    int y = APP_CONTENT_INSET_Y;
    constexpr int x = APP_CONTENT_X;
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_LABEL, BLACK);
    d.setCursor(x, y);
    d.print("Send  max 32 bytes");
    y += 14;
    d.drawRect(x, y, 232, 28, APP_COLOR_MUTED);
    d.setTextColor(APP_COLOR_VALUE, BLACK);
    d.setCursor(x + 4, y + 10);
    d.print(g_send_buf);
    const int caret_x = x + 4 + d.textWidth(g_send_buf);
    d.fillRect(caret_x, y + 8, 2, 12, APP_COLOR_MENU_KEY);
    y += 36;
    char len_buf[16];
    snprintf(len_buf, sizeof(len_buf), "%d/32", g_send_len);
    drawInfoLine(x, y, "Len", len_buf);
    drawInfoLine(x, y, "Stat", g_status_msg);

    const int hint_y = 135 - 12;
    int cx = APP_CONTENT_X;
    cx += drawTextBadge(cx, hint_y, "Enter", 1);
    d.setTextSize(1);
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(cx, hint_y);
    d.print("tx ");
    cx += 22;
    cx += drawTextBadge(cx, hint_y, "Bk", 1);
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(cx, hint_y);
    d.print("del");
}

static void drawLogPage() {
    auto& d = M5Cardputer.Display;
    beginAppScreen("CC1101");
    int y = APP_CONTENT_INSET_Y;
    constexpr int x = APP_CONTENT_X;
    d.setTextSize(1);
    if (g_log_count == 0) {
        d.setTextColor(APP_COLOR_HINT, BLACK);
        d.setCursor(x, y);
        d.print("No packets yet");
        return;
    }
    const int max_scroll = g_log_count > CC1101_LOG_VISIBLE ? g_log_count - CC1101_LOG_VISIBLE : 0;
    if (g_log_scroll > max_scroll) {
        g_log_scroll = max_scroll;
    }
    for (int i = 0; i < CC1101_LOG_VISIBLE; ++i) {
        const int idx = g_log_scroll + i;
        if (idx >= g_log_count) {
            break;
        }
        const Cc1101LogItem& it = g_log[idx];
        d.setTextColor(it.tx ? APP_COLOR_WARN : APP_COLOR_OK, BLACK);
        d.setCursor(x, y);
        d.print(it.tx ? "TX" : "RX");
        d.setTextColor(APP_COLOR_VALUE, BLACK);
        d.setCursor(x + 18, y);
        d.print(it.text);
        if (!it.tx) {
            char meta[16];
            snprintf(meta, sizeof(meta), "%.0f", it.rssi);
            d.setTextColor(APP_COLOR_HINT, BLACK);
            d.setCursor(200, y);
            d.print(meta);
        }
        y += 12;
    }
}

static void drawConfigPage() {
    auto& d = M5Cardputer.Display;
    beginAppScreen("CC1101");
    int y = APP_CONTENT_INSET_Y;
    constexpr int x = APP_CONTENT_X;
    d.setTextSize(1);

    struct Row {
        const char* label;
        char value[20];
    } rows[4] = {
        {"Freq", {}},
        {"Power", {}},
        {"Rate", {}},
        {"White", {}},
    };
    snprintf(rows[0].value, sizeof(rows[0].value), "%.2f MHz", g_freq_mhz);
    snprintf(rows[1].value, sizeof(rows[1].value), "%d dBm",
             static_cast<int>(currentPowerDbm()));
    snprintf(rows[2].value, sizeof(rows[2].value), "%.1f kbps", currentRateKbps());
    strncpy(rows[3].value, g_whitening ? "on" : "off", sizeof(rows[3].value));

    for (int i = 0; i < 4; ++i) {
        const bool sel = i == g_cfg_row;
        if (sel) {
            d.fillRoundRect(x, y - 1, 232, 12, 2, APP_COLOR_MENU_KEY);
        }
        d.setTextColor(sel ? BLACK : APP_COLOR_LABEL, sel ? APP_COLOR_MENU_KEY : BLACK);
        d.setCursor(x + 3, y + 1);
        d.print(rows[i].label);
        d.setTextColor(sel ? BLACK : APP_COLOR_VALUE, sel ? APP_COLOR_MENU_KEY : BLACK);
        d.setCursor(x + 70, y + 1);
        d.print(rows[i].value);
        y += 14;
    }
    d.setTextColor(APP_COLOR_HINT, BLACK);
    d.setCursor(x, y + 4);
    d.print("Both ends must match RF");
}

static constexpr int CC1101_HELP_LINES = 26;

static void fillHelpLines(AppHelpLine* lines) {
    int n = 0;
    lines[n++] = appHelpTextColored("Need CC1101 433M SPI module", APP_COLOR_WARN);
    lines[n++] = appHelpText("8-pin, antenna, 387-464 MHz");
    lines[n++] = appHelpTextColored("Need external 5V-3.3V buck", APP_COLOR_WARN);
    lines[n++] = appHelpTextColored("3.3V ONLY, NEVER 5V", APP_COLOR_ERROR);
    lines[n++] = appHelpText("Buck in: #6 5VOUT, not 5VIN");
    lines[n++] = appHelpText("EXT14 and Grove have no 3.3V");
    lines[n++] = appHelpLabelText("1-8", APP_COLOR_LABEL, " module pin numbers");
    lines[n++] = appHelpLabelText("#n", APP_COLOR_LABEL, " EXT14 header pins");
    lines[n++] = appHelpKey('r', "re-detect module");
    lines[n++] = appHelpKey('w', "pin diagrams / buy guide");
    lines[n++] = appHelpKey('t', "send ping CP-n");
    lines[n++] = appHelpKey('s', "type and send text");
    lines[n++] = appHelpKey('l', "listen on / off");
    lines[n++] = appHelpKey('o', "packet log");
    lines[n++] = appHelpKey('c', "freq / power / rate");
    lines[n++] = appHelpArrows("freq on Live; cfg row/value");
    lines[n++] = appHelpBadge("Enter", "send typed packet");
    lines[n++] = appHelpBadge("Bk", "delete typed char");
    lines[n++] = appHelpBadge("ESC", "back nested view");
    lines[n++] = appHelpText("Two units: same freq/rate/white");
    lines[n++] = appHelpText("Rate limited to 1.2-19.2 kbps");
    lines[n++] = appHelpText("Packet length 1-32 bytes");
    lines[n++] = appHelpText("Default 433.92 MHz / 4.8 kbps");
    lines[n++] = appHelpText("Open field range about 380 m");
    lines[n++] = appHelpText("Shares SPI with microSD");
    lines[n++] = appHelpText("Cap GNSS uses G13/G15 too");
    (void)n;
}

static void drawCc1101Help() {
    AppHelpLine lines[CC1101_HELP_LINES];
    fillHelpLines(lines);
    const int pages = appHelpPageCount(CC1101_HELP_LINES);
    drawAppHelpLines("CC1101", lines, CC1101_HELP_LINES, g_help_page);
    (void)pages;
}

static void drawCc1101Screen() {
    if (g_help_visible) {
        drawCc1101Help();
        return;
    }
    switch (g_view) {
        case Cc1101View::Wire:
            drawWirePage();
            break;
        case Cc1101View::Send:
            drawSendPage();
            break;
        case Cc1101View::Log:
            drawLogPage();
            break;
        case Cc1101View::Config:
            drawConfigPage();
            break;
        case Cc1101View::Live:
        default:
            drawLivePage();
            break;
    }
    g_last_draw_ms = millis();
}

static void clampFreq() {
    if (g_freq_mhz < CC1101_FREQ_MIN) {
        g_freq_mhz = CC1101_FREQ_MIN;
    }
    if (g_freq_mhz > CC1101_FREQ_MAX) {
        g_freq_mhz = CC1101_FREQ_MAX;
    }
}

static void adjustCc1101Freq(const int delta_steps) {
    g_freq_mhz += static_cast<float>(delta_steps) * CC1101_FREQ_STEP;
    clampFreq();
    if (g_chip_ok) {
        stopCc1101Radio();
        const int state = g_radio.setFrequency(g_freq_mhz);
        if (state != RADIOLIB_ERR_NONE) {
            snprintf(g_status_msg, sizeof(g_status_msg), "freq err %d", state);
        } else {
            setCc1101Status("freq set");
        }
        startListenIfWanted();
    }
    saveCc1101Prefs();
}

static void applyConfigDelta(const int delta) {
    if (delta == 0) {
        return;
    }
    switch (static_cast<Cc1101CfgRow>(g_cfg_row)) {
        case Cc1101CfgRow::Freq:
            adjustCc1101Freq(delta);
            return;
        case Cc1101CfgRow::Power:
            g_pwr_idx += delta;
            if (g_pwr_idx < 0) {
                g_pwr_idx = 0;
            }
            if (g_pwr_idx >= CC1101_PWR_COUNT) {
                g_pwr_idx = CC1101_PWR_COUNT - 1;
            }
            break;
        case Cc1101CfgRow::Rate:
            g_rate_idx += delta;
            if (g_rate_idx < 0) {
                g_rate_idx = 0;
            }
            if (g_rate_idx >= CC1101_RATE_COUNT) {
                g_rate_idx = CC1101_RATE_COUNT - 1;
            }
            break;
        case Cc1101CfgRow::White:
            g_whitening = !g_whitening;
            break;
        default:
            break;
    }
    saveCc1101Prefs();
    if (g_chip_ok) {
        stopCc1101Radio();
        applyRadioConfig();
        startListenIfWanted();
        setCc1101Status("cfg set");
    }
}

static void redetectModule() {
    setCc1101Status("init...");
    drawCc1101Screen();
    if (initCc1101Chip()) {
        g_view = Cc1101View::Live;
    } else {
        g_view = Cc1101View::Wire;
        g_wire_page = 0;
    }
    drawCc1101Screen();
}

static void toggleListen() {
    if (!g_chip_ok) {
        setCc1101Status("no chip");
        return;
    }
    g_listen_wanted = !g_listen_wanted;
    if (g_listen_wanted) {
        startListenIfWanted();
    } else {
        stopCc1101Radio();
        setCc1101Status("idle");
    }
}

static char lowerKey(const char raw) {
    if (raw >= 'A' && raw <= 'Z') {
        return static_cast<char>(raw - 'A' + 'a');
    }
    return raw;
}

static int cc1101HidAxis(const Keyboard_Class::KeysState& status, const bool vertical) {
    for (const uint8_t hid : status.hid_keys) {
        if (vertical) {
            if (hid == 0x52) {
                return -1; // Up
            }
            if (hid == 0x51) {
                return 1; // Down
            }
        } else {
            if (hid == 0x50) {
                return -1; // Left
            }
            if (hid == 0x4F) {
                return 1; // Right
            }
        }
    }
    for (const char c : status.word) {
        if (vertical) {
            if (c == ';') {
                return -1;
            }
            if (c == '.') {
                return 1;
            }
        } else {
            if (c == ',') {
                return -1;
            }
            if (c == '/') {
                return 1;
            }
        }
    }
    return 0;
}

static void handleSendKeys(const Keyboard_Class::KeysState& status) {
    if (status.enter) {
        sendTypedPacket();
        drawCc1101Screen();
        return;
    }
    if (status.del && g_send_len > 0) {
        --g_send_len;
        g_send_buf[g_send_len] = '\0';
        drawCc1101Screen();
        return;
    }
    bool changed = false;
    if (status.space && g_send_len < CC1101_SEND_MAX) {
        g_send_buf[g_send_len++] = ' ';
        g_send_buf[g_send_len] = '\0';
        changed = true;
    }
    for (const char raw : status.word) {
        if (g_send_len >= CC1101_SEND_MAX) {
            break;
        }
        if (raw < 32 || raw > 126) {
            continue;
        }
        g_send_buf[g_send_len++] = raw;
        g_send_buf[g_send_len] = '\0';
        changed = true;
    }
    if (changed) {
        drawCc1101Screen();
    }
}

static void gotoHomeView() {
    g_view = g_chip_ok ? Cc1101View::Live : Cc1101View::Wire;
}

} // namespace

void enterCc1101App() {
    leaveCc1101App();
    loadCc1101Prefs();
    g_help_visible = false;
    g_help_page = 0;
    g_wire_page = 0;
    g_listen_wanted = true;
    g_tx_count = 0;
    g_rx_count = 0;
    g_log_count = 0;
    g_log_scroll = 0;
    g_send_len = 0;
    g_send_buf[0] = '\0';
    g_cfg_row = 0;
    setCc1101Status("init...");
    if (initCc1101Chip()) {
        g_view = Cc1101View::Live;
    } else {
        g_view = Cc1101View::Wire;
    }
    drawCc1101Screen();
}

void leaveCc1101App() {
    g_help_visible = false;
    stopCc1101Radio();
    if (g_chip_ok) {
        g_radio.sleep();
    }
    g_chip_ok = false;
}

void updateCc1101App() {
    if (g_help_visible) {
        return;
    }
    const uint32_t now = millis();
    pollCc1101Rx();
    if (g_view == Cc1101View::Live && now - g_last_draw_ms >= 400) {
        if (g_chip_ok) {
            drawLivePage();
            g_last_draw_ms = now;
        }
    }
}

void handleCc1101App(const Keyboard_Class::KeysState& status) {
    if (g_help_visible) {
        for (const char raw : status.word) {
            if (lowerKey(raw) == 'h') {
                g_help_visible = false;
                drawCc1101Screen();
                return;
            }
        }
        const int delta = getHelpNavDelta(status);
        if (delta != 0) {
            g_help_page =
                applyHelpPageDelta(g_help_page, appHelpPageCount(CC1101_HELP_LINES), delta);
            drawCc1101Help();
        }
        return;
    }

    if (g_view == Cc1101View::Send) {
        handleSendKeys(status);
        return;
    }

    if (g_view == Cc1101View::Wire) {
        int delta = getMenuNavDelta(status);
        if (delta == 0) {
            delta = getBracketNavDelta(status);
        }
        if (delta != 0) {
            g_wire_page = (g_wire_page + delta + CC1101_WIRE_PAGES) % CC1101_WIRE_PAGES;
            drawCc1101Screen();
            return;
        }
    }

    if (g_view == Cc1101View::Log) {
        int delta = getMenuNavDelta(status);
        if (delta == 0) {
            delta = getBracketNavDelta(status);
        }
        if (delta != 0 && g_log_count > 0) {
            g_log_scroll += delta;
            if (g_log_scroll < 0) {
                g_log_scroll = 0;
            }
            const int max_scroll =
                g_log_count > CC1101_LOG_VISIBLE ? g_log_count - CC1101_LOG_VISIBLE : 0;
            if (g_log_scroll > max_scroll) {
                g_log_scroll = max_scroll;
            }
            drawCc1101Screen();
            return;
        }
    }

    if (g_view == Cc1101View::Config) {
        const int ud = cc1101HidAxis(status, true);
        if (ud != 0) {
            g_cfg_row += ud;
            if (g_cfg_row < 0) {
                g_cfg_row = 0;
            }
            if (g_cfg_row >= static_cast<int>(Cc1101CfgRow::Count)) {
                g_cfg_row = static_cast<int>(Cc1101CfgRow::Count) - 1;
            }
            drawCc1101Screen();
            return;
        }
        int lr = cc1101HidAxis(status, false);
        if (lr == 0) {
            lr = getBracketNavDelta(status);
        }
        if (lr != 0) {
            applyConfigDelta(lr);
            drawCc1101Screen();
            return;
        }
    }

    for (const char raw : status.word) {
        const char c = lowerKey(raw);
        if (c == 'h') {
            g_help_visible = true;
            g_help_page = 0;
            drawCc1101Help();
            return;
        }
        if (c == 'r') {
            redetectModule();
            return;
        }
        if (c == 'w') {
            g_view = Cc1101View::Wire;
            g_wire_page = 0;
            drawCc1101Screen();
            return;
        }
        if (!g_chip_ok) {
            continue;
        }
        if (c == 't') {
            sendCc1101Ping();
            drawCc1101Screen();
            return;
        }
        if (c == 'l') {
            toggleListen();
            drawCc1101Screen();
            return;
        }
        if (c == 's') {
            g_view = Cc1101View::Send;
            drawCc1101Screen();
            return;
        }
        if (c == 'o') {
            g_view = Cc1101View::Log;
            g_log_scroll = 0;
            drawCc1101Screen();
            return;
        }
        if (c == 'c') {
            g_view = Cc1101View::Config;
            g_cfg_row = 0;
            drawCc1101Screen();
            return;
        }
    }

    if (g_view == Cc1101View::Live) {
        const int delta = getMenuNavDelta(status);
        if (delta != 0) {
            adjustCc1101Freq(delta);
            drawCc1101Screen();
        }
    }
}

bool closeCc1101Help() {
    if (!g_help_visible) {
        return false;
    }
    g_help_visible = false;
    drawCc1101Screen();
    return true;
}

bool isCc1101HelpVisible() {
    return g_help_visible;
}

bool handleCc1101Back() {
    if (g_help_visible) {
        return closeCc1101Help();
    }
    if (g_view == Cc1101View::Live) {
        return false;
    }
    if (g_view == Cc1101View::Wire && !g_chip_ok) {
        return false;
    }
    gotoHomeView();
    drawCc1101Screen();
    return true;
}

void getCc1101ShotFeature(char* out, const size_t out_len) {
    if (out == nullptr || out_len == 0) {
        return;
    }
    const char* feature = "live";
    if (g_help_visible) {
        feature = "help";
    } else {
        switch (g_view) {
            case Cc1101View::Wire:
                feature = "wire";
                break;
            case Cc1101View::Send:
                feature = "send";
                break;
            case Cc1101View::Log:
                feature = "log";
                break;
            case Cc1101View::Config:
                feature = "cfg";
                break;
            case Cc1101View::Live:
            default:
                feature = "live";
                break;
        }
    }
    strncpy(out, feature, out_len - 1);
    out[out_len - 1] = '\0';
}
