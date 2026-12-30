#include "ls027_ui.h"
#include <cstdio>
#include <cstring>

// M5GFX 自带的 u8g2 格式字库，词库和米家已在用，不会额外占 Flash
extern "C" const uint8_t lgfx_efont_cn_14[];

namespace {

constexpr int kW = 400;
constexpr int kH = 240;
constexpr uint16_t kBlack = 0;
constexpr uint16_t kWhite = 1;
constexpr int kEdge = 10;
constexpr int kHeaderH = 24;
constexpr int kFooterY = 218;
constexpr int kBadgeH = 16;
constexpr int kBadgePad = 4;
constexpr int kBadgeGap = 5;

struct Ls027UiHint {
    const char* key;
    const char* text;
};

const uint8_t* const kFont = lgfx_efont_cn_14;

struct BitReader {
    const uint8_t* ptr;
    int pos;

    int bits(const int count) {
        int value = ptr[0] >> pos;
        pos += count;
        if (pos >= 8) {
            pos -= 8;
            ++ptr;
            value |= ptr[0] << (count - pos);
        }
        return value & ((1 << count) - 1);
    }

    int signedBits(const int count) {
        return bits(count) - (1 << (count - 1));
    }
};

struct Glyph {
    int w;
    int h;
    int x;
    int y;
    int advance;
};

int be16(const uint8_t* p) {
    return (p[0] << 8) | p[1];
}

const uint8_t* findGlyph(const uint16_t code) {
    const uint8_t* p = kFont + 23;
    if (code <= 255) {
        if (code >= 'a') {
            p += be16(kFont + 19);
        } else if (code >= 'A') {
            p += be16(kFont + 17);
        }
        for (; p[1] != 0; p += p[1]) {
            if (p[0] == code) {
                return p + 2;
            }
        }
        return nullptr;
    }
    p += be16(kFont + 21);
    const uint8_t* lut = p;
    int last;
    do {
        p += be16(lut);
        last = be16(lut + 2);
        lut += 4;
    } while (last < code);
    for (int e = be16(p); e != 0; p += p[2], e = be16(p)) {
        if (e == code) {
            return p + 3;
        }
    }
    return nullptr;
}

uint16_t nextCode(const char*& s) {
    const uint8_t c = static_cast<uint8_t>(*s++);
    if (c < 0x80) {
        return c;
    }
    int extra = 0;
    uint16_t code = '?';
    if ((c & 0xE0) == 0xC0) {
        extra = 1;
        code = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        extra = 2;
        code = c & 0x0F;
    } else {
        while ((static_cast<uint8_t>(*s) & 0xC0) == 0x80) {
            ++s;
        }
        return '?';
    }
    while (extra-- > 0 && (static_cast<uint8_t>(*s) & 0xC0) == 0x80) {
        code = static_cast<uint16_t>((code << 6) | (static_cast<uint8_t>(*s++) & 0x3F));
    }
    return code;
}

const uint8_t* readGlyph(const uint16_t code, BitReader& reader, Glyph& g) {
    const uint8_t* data = findGlyph(code);
    if (data == nullptr) {
        data = findGlyph('?');
        if (data == nullptr) {
            return nullptr;
        }
    }
    reader = BitReader{data, 0};
    g.w = reader.bits(kFont[4]);
    g.h = reader.bits(kFont[5]);
    g.x = reader.signedBits(kFont[6]);
    g.y = reader.signedBits(kFont[7]);
    g.advance = reader.signedBits(kFont[8]);
    return data;
}

void drawGlyph(Adafruit_GFX& lcd, BitReader& reader, const Glyph& g, const int x, const int y,
               const uint16_t color, const int scale) {
    if (g.w == 0 || g.h == 0) {
        return;
    }
    const int baseline = static_cast<int8_t>(kFont[10]) + static_cast<int8_t>(kFont[12]);
    const int gx = x + g.x * scale;
    const int gy = y + (baseline - g.y - g.h) * scale;
    int lx = 0;
    int ly = 0;
    while (ly < g.h) {
        const int runs[2] = {reader.bits(kFont[2]), reader.bits(kFont[3])};
        do {
            for (int on = 0; on < 2; ++on) {
                int left = runs[on];
                while (left > 0) {
                    const int len = left > g.w - lx ? g.w - lx : left;
                    if (on) {
                        lcd.fillRect(gx + lx * scale, gy + ly * scale, len * scale, scale, color);
                    }
                    left -= len;
                    lx += len;
                    if (lx == g.w) {
                        lx = 0;
                        ++ly;
                    }
                }
            }
        } while (reader.bits(1) != 0);
    }
}

int badgeWidth(const char* key) {
    const int w = ls027UiTextWidth(key) + kBadgePad * 2;
    return w < kBadgeH ? kBadgeH : w;
}

// 黑底白字按键徽章，返回占用宽度
int drawBadge(Adafruit_GFX& lcd, const int x, const int y, const char* key) {
    const int w = badgeWidth(key);
    lcd.fillRoundRect(x, y, w, kBadgeH, 3, kBlack);
    ls027UiText(lcd, x + (w - ls027UiTextWidth(key)) / 2, y + 1, key, kWhite);
    return w;
}

int hintWidth(const Ls027UiHint& hint) {
    return badgeWidth(hint.key) + kBadgeGap + ls027UiTextWidth(hint.text);
}

void drawHint(Adafruit_GFX& lcd, const int x, const int y, const Ls027UiHint& hint) {
    const int w = drawBadge(lcd, x, y, hint.key);
    ls027UiText(lcd, x + w + kBadgeGap, y + 1, hint.text);
}

void drawPageFrame(Adafruit_GFX& lcd, const char* title, const char* subtitle) {
    lcd.fillScreen(kWhite);
    lcd.fillRect(0, 0, kW, kHeaderH, kBlack);
    const int w = ls027UiText(lcd, kEdge, 5, title, kWhite);
    ls027UiText(lcd, kEdge + w + 12, 5, subtitle, kWhite);
    lcd.drawFastHLine(0, kFooterY - 5, kW, kBlack);
}

// 帮助页以外的界面用默认英文字体
int asciiWidth(const char* text, const int size) {
    return static_cast<int>(strlen(text)) * 6 * size;
}

void asciiText(Adafruit_GFX& lcd, const int x, const int y, const char* text,
               const uint16_t color = kBlack, const int size = 2) {
    lcd.setFont(nullptr);
    lcd.setTextWrap(false);
    lcd.setTextSize(size);
    lcd.setTextColor(color);
    lcd.setCursor(x, y);
    lcd.print(text);
    lcd.setTextSize(1);
    lcd.setTextColor(kBlack);
    lcd.setTextWrap(true);
}

void drawKeyColumn(Adafruit_GFX& lcd, const int x, const int y, const int text_dx,
                   const Ls027UiHint* items, const int count) {
    for (int i = 0; i < count; ++i) {
        const int row_y = y + i * 20;
        drawBadge(lcd, x, row_y, items[i].key);
        ls027UiText(lcd, x + text_dx, row_y + 1, items[i].text);
    }
}

void drawInfoRow(Adafruit_GFX& lcd, const int y, const char* label, const char* value) {
    ls027UiText(lcd, kEdge, y, label);
    ls027UiText(lcd, kEdge + 84, y, value);
}

void drawHelpKeys(Adafruit_GFX& lcd, const char* back_key) {
    static const Ls027UiHint kLeft[] = {
        {"f", "字体展示"},     {"方向键", "切换字体"},   {"q", "毫秒秒表"},
        {"e", "倒计时"},       {"BtnGO", "开始 / 暂停"}, {"x", "重置计时"},
        {"左右", "选择时分秒"}, {"上下", "调整倒计时"},   {"k", "时钟"},
    };
    const Ls027UiHint right[] = {
        {"- =", "调整时钟字号"}, {"t", "测试图与动画"}, {"上下", "切换测试图"},
        {"i", "画面反色"},       {"c", "清屏为白色"},   {"o", "开关屏幕显示"},
        {"r", "重新初始化"},     {"w", "接线说明"},     {back_key, "返回主菜单"},
    };
    drawKeyColumn(lcd, kEdge, 31, 58, kLeft, 9);
    drawKeyColumn(lcd, 208, 31, 44, right, 9);
}

void drawHelpStatus(Adafruit_GFX& lcd, const Ls027UiStatus& status) {
    char buf[48];
    int y = 32;
    drawInfoRow(lcd, y, "当前页面", status.mode);
    y += 18;
    drawInfoRow(lcd, y, "最近操作", status.last_action);
    y += 18;
    drawInfoRow(lcd, y, "显示颜色", status.inverted ? "已反色" : "正常");
    y += 18;
    snprintf(buf, sizeof(buf), "%u 次", status.refresh_count);
    drawInfoRow(lcd, y, "刷新次数", buf);
    y += 18;
    drawInfoRow(lcd, y, "屏幕型号", "Sharp LS027B7DH01A  400x240");
    y += 18;
    drawInfoRow(lcd, y, "通信参数", "SPI 2 MHz，低位在前，模式 0");
    y += 21;
    lcd.drawFastHLine(kEdge, y, kW - kEdge * 2, kBlack);
    y += 7;
    ls027UiText(lcd, kEdge, y, "屏幕无背光，需要借助环境光观看。");
    y += 18;
    ls027UiText(lcd, kEdge, y, "按 o 关闭显示后，再按 o 或 h 即可恢复。");
    y += 18;
    ls027UiText(lcd, kEdge, y, "使用期间机身彩屏关闭，退出后自动恢复。");
}

void asciiCentered(Adafruit_GFX& lcd, const int cx, const int y, const char* text,
                   const uint16_t color = kBlack, const int size = 1) {
    asciiText(lcd, cx - (asciiWidth(text, size) - size) / 2, y, text, color, size);
}

void drawWireLine(Adafruit_GFX& lcd, const int x0, const int x1, const int y, const bool power) {
    lcd.fillRect(x0, y - (power ? 1 : 0), x1 - x0, power ? 3 : 2, kBlack);
    lcd.fillCircle(x0, y, 4, kBlack);
    lcd.fillCircle(x1, y, 4, kBlack);
}

// 第 1 页：两端设备之间的连线图，同网络的脚合并成一根线
void drawWireLinks(Adafruit_GFX& lcd) {
    struct Link {
        const char* pins;
        const char* signal;
        const char* ext;
        bool power;
    };
    static const Link kLinks[] = {
        {"1", "SCLK", "#7 G40", false},  {"2", "SI", "#9 G14", false},
        {"3", "SCS", "#13 G5", false},   {"5", "DISP", "#5 G6", false},
        {"6,7", "VDD/VDDA", "#6 5V", true}, {"4,8-10", "GND*", "#4 GND", true},
    };
    constexpr int kLeft = 112;
    constexpr int kRight = 288;
    lcd.drawRoundRect(6, 30, kLeft - 6, 164, 6, kBlack);
    lcd.drawRoundRect(7, 31, kLeft - 8, 162, 5, kBlack);
    lcd.drawRoundRect(kRight, 30, kW - 6 - kRight, 164, 6, kBlack);
    lcd.drawRoundRect(kRight + 1, 31, kW - 8 - kRight, 162, 5, kBlack);
    asciiCentered(lcd, 59, 37, "LS027 PIN");
    asciiCentered(lcd, 341, 37, "ADV EXT14");
    lcd.drawFastHLine(8, 48, kLeft - 10, kBlack);
    lcd.drawFastHLine(kRight + 2, 48, kW - 10 - kRight, kBlack);
    for (int i = 0; i < 6; ++i) {
        const int y = 62 + i * 23;
        const Link& link = kLinks[i];
        asciiText(lcd, kLeft - 10 - asciiWidth(link.pins, 2), y - 6, link.pins);
        drawWireLine(lcd, kLeft, kRight, y + 6, link.power);
        asciiCentered(lcd, 200, y - 6, link.signal);
        asciiText(lcd, kRight + 11, y - 6, link.ext);
    }
    asciiCentered(lcd, 200, 201, "*4 EXTCOMIN  8 EXTMODE  9 VSS  10 VSSA");
}

// 第 2 页：EXT14 与 FPC 的实际脚位
void drawWireLayout(Adafruit_GFX& lcd) {
    struct ExtPin {
        const char* name;
        const char* target;
        const char* signal;
    };
    // 正对 14P 插孔、屏幕侧朝上：上排奇数脚，下排偶数脚
    static const ExtPin kExt[14] = {
        {"G3", nullptr, nullptr},   {"5VIN", nullptr, "NO USE"}, {"G4", nullptr, nullptr},
        {"GND", "4,8-10", "GND"},   {"G6", "5", "DISP"},         {"5V", "6,7", "VDD"},
        {"G40", "1", "SCLK"},       {"G8", nullptr, nullptr},    {"G14", "2", "SI"},
        {"G9", nullptr, nullptr},   {"G39", nullptr, nullptr},   {"G13", nullptr, nullptr},
        {"G5", "3", "SCS"},         {"G15", nullptr, nullptr},
    };
    constexpr int kCellW = 54;
    constexpr int kCellH = 44;
    constexpr int kX0 = (kW - kCellW * 7) / 2;
    constexpr int kY0 = 42;
    asciiText(lcd, kX0, 29, "< PWR SW", kBlack, 1);
    asciiCentered(lcd, 200, 29, "EXT14: SCREEN SIDE UP");
    asciiText(lcd, kW - kX0 - asciiWidth("microSD >", 1), 29, "microSD >", kBlack, 1);
    lcd.drawRoundRect(kX0 - 5, kY0 - 3, kCellW * 7 + 10, kCellH * 2 + 8, 5, kBlack);
    for (int i = 0; i < 14; ++i) {
        const ExtPin& pin = kExt[i];
        const int x = kX0 + (i / 2) * kCellW + 1;
        const int y = kY0 + (i % 2) * (kCellH + 2);
        const int cx = x + (kCellW - 2) / 2;
        char label[12];
        snprintf(label, sizeof(label), "#%d %s", i + 1, pin.name);
        if (pin.target != nullptr) {
            lcd.fillRoundRect(x, y, kCellW - 2, kCellH, 3, kBlack);
            asciiCentered(lcd, cx, y + 4, label, kWhite);
            const bool wide = strlen(pin.target) > 3;
            asciiCentered(lcd, cx, y + (wide ? 19 : 15), pin.target, kWhite, wide ? 1 : 2);
            asciiCentered(lcd, cx, y + 33, pin.signal, kWhite);
        } else {
            asciiCentered(lcd, cx, y + 4, label);
            lcd.drawCircle(cx, y + 22, 6, kBlack);
            if (pin.signal != nullptr) {
                lcd.drawLine(cx - 4, y + 18, cx + 4, y + 26, kBlack);
                lcd.drawLine(cx - 4, y + 26, cx + 4, y + 18, kBlack);
                asciiCentered(lcd, cx, y + 33, pin.signal);
            }
        }
    }

    // 显示面朝上、排线朝下：左 10 右 1
    static const char* const kFpc[10] = {"SCLK", "SI",  "SCS",  "COMIN", "DISP",
                                         "VDDA", "VDD", "MODE", "VSS",   "VSSA"};
    constexpr int kPitch = 38;
    constexpr int kFx = (kW - kPitch * 10) / 2;
    asciiCentered(lcd, 200, 142, "LS027 FPC: face up, cable down");
    lcd.drawRect(kFx - 3, 153, kPitch * 10 + 6, 50, kBlack);
    for (int i = 0; i < 10; ++i) {
        const int pin = 10 - i;
        const int cx = kFx + i * kPitch + kPitch / 2;
        char num[4];
        snprintf(num, sizeof(num), "%d", pin);
        lcd.fillRect(cx - 9, 153, 19, 6, kBlack);
        asciiCentered(lcd, cx, 164, num, kBlack, 2);
        asciiCentered(lcd, cx, 186, kFpc[i]);
    }
}

} // namespace

int ls027UiTextWidth(const char* text, const int scale) {
    int width = 0;
    while (text != nullptr && *text != '\0') {
        BitReader reader{};
        Glyph g{};
        if (readGlyph(nextCode(text), reader, g) != nullptr) {
            width += g.advance * scale;
        }
    }
    return width;
}

int ls027UiText(Adafruit_GFX& lcd, const int x, const int y, const char* text,
                const uint16_t color, const int scale) {
    int width = 0;
    while (text != nullptr && *text != '\0') {
        BitReader reader{};
        Glyph g{};
        if (readGlyph(nextCode(text), reader, g) != nullptr) {
            drawGlyph(lcd, reader, g, x + width, y, color, scale);
            width += g.advance * scale;
        }
    }
    return width;
}

void ls027UiTextCentered(Adafruit_GFX& lcd, const int y, const char* text, const int scale) {
    ls027UiText(lcd, (kW - ls027UiTextWidth(text, scale)) / 2, y, text, kBlack, scale);
}

void ls027UiToast(Adafruit_GFX& lcd, const char* text) {
    const int w = asciiWidth(text, 2) + 20;
    const int h = 28;
    const int x = (kW - w) / 2;
    const int y = kH - h - 14;
    lcd.fillRoundRect(x - 2, y - 2, w + 4, h + 4, 6, kWhite);
    lcd.fillRoundRect(x, y, w, h, 4, kBlack);
    asciiText(lcd, x + 11, y + 7, text, kWhite);
}

void ls027UiBattery(Adafruit_GFX& lcd, const int level, const int mv) {
    // 与机身顶栏同款：正极朝左，从远离正极的一侧开始填
    constexpr int kSegs = 5;
    constexpr int kSegW = 4;
    constexpr int kSegH = 10;
    constexpr int kGap = 2;
    constexpr int kInset = 3; // 2px 边框 + 1px 空隙
    constexpr int kBodyW = kSegs * kSegW + (kSegs - 1) * kGap + kInset * 2;
    constexpr int kBodyH = kSegH + kInset * 2;
    constexpr int kHeadW = 3;
    constexpr int kY = 8;
    constexpr int kBodyX = kW - kEdge - kBodyW;
    constexpr int kHeadX = kBodyX - kHeadW;

    lcd.fillRect(kW / 2, kY, kW / 2, kBodyH, kWhite);
    lcd.fillRect(kHeadX, kY + 5, kHeadW, kBodyH - 10, kBlack);
    lcd.drawRect(kBodyX, kY, kBodyW, kBodyH, kBlack);
    lcd.drawRect(kBodyX + 1, kY + 1, kBodyW - 2, kBodyH - 2, kBlack);

    char text[16];
    if (level < 0) {
        snprintf(text, sizeof(text), "--%%");
    } else {
        const int filled = (level + 19) / 20;
        for (int i = kSegs - filled; i < kSegs; ++i) {
            lcd.fillRect(kBodyX + kInset + i * (kSegW + kGap), kY + kInset, kSegW, kSegH, kBlack);
        }
        const int cv = (mv + 5) / 10;
        snprintf(text, sizeof(text), "%d.%02dV %d%%", cv / 100, cv % 100, level);
    }
    asciiText(lcd, kHeadX - 6 - asciiWidth(text, 2), kY + 1, text);
}

void ls027UiHelp(Adafruit_GFX& lcd, const int page, const char* back_key,
                 const Ls027UiStatus& status) {
    drawPageFrame(lcd, "帮助", page == 0 ? "LS027 快捷键" : "LS027 状态与说明");
    if (page == 0) {
        drawHelpKeys(lcd, back_key);
    } else {
        drawHelpStatus(lcd, status);
    }
    const Ls027UiHint nav = {"方向键", "翻页"};
    drawHint(lcd, kEdge, kFooterY, nav);
    char pages[8];
    snprintf(pages, sizeof(pages), "%d/%d", page + 1, LS027_UI_HELP_PAGES);
    ls027UiTextCentered(lcd, kFooterY + 1, pages);
    const Ls027UiHint close = {"h", "关闭"};
    drawHint(lcd, kW - kEdge - hintWidth(close), kFooterY, close);
}

void ls027UiWire(Adafruit_GFX& lcd, const int page, const char* back_key) {
    lcd.fillScreen(kWhite);
    lcd.fillRect(0, 0, kW, kHeaderH, kBlack);
    asciiText(lcd, kEdge, 5, "WIRING", kWhite);
    asciiText(lcd, 100, 9, page == 0 ? "Connections" : "Pin positions: black cells show panel pins",
              kWhite, 1);
    if (page == 0) {
        drawWireLinks(lcd);
    } else {
        drawWireLayout(lcd);
    }
    const char* warn = "WARNING: do not put 5V on SCLK / SI / SCS";
    lcd.fillRect(0, 212, kW, 12, kBlack);
    asciiCentered(lcd, 200, 214, warn, kWhite);
    char hint[48];
    snprintf(hint, sizeof(hint), "arrows page %d/%d    %s / w back", page + 1,
             LS027_UI_WIRE_PAGES, back_key);
    asciiCentered(lcd, 200, 229, hint);
}
