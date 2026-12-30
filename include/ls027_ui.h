#pragma once

#include <Adafruit_GFX.h>
#include <stdint.h>

// LS027 外接屏界面：帮助页用中文，其余用英文。颜色约定同 Adafruit SharpMem：0 黑，1 白。
static constexpr int LS027_UI_HELP_PAGES = 2;
static constexpr int LS027_UI_WIRE_PAGES = 2;

struct Ls027UiStatus {
    const char* mode;
    const char* last_action;
    bool inverted;
    unsigned refresh_count;
};

// 复用固件里已有的 efontCN_14 字库，直接画到 1-bit 画布
int ls027UiTextWidth(const char* text, int scale = 1);
int ls027UiText(Adafruit_GFX& lcd, int x, int y, const char* text, uint16_t color = 0,
                int scale = 1);
void ls027UiTextCentered(Adafruit_GFX& lcd, int y, const char* text, int scale = 1);
void ls027UiToast(Adafruit_GFX& lcd, const char* text);
// 右上角电池信息：电压 + 百分比 + 五格图标；level < 0 表示读数无效
void ls027UiBattery(Adafruit_GFX& lcd, int level, int mv);
void ls027UiHelp(Adafruit_GFX& lcd, int page, const char* back_key, const Ls027UiStatus& status);
void ls027UiWire(Adafruit_GFX& lcd, int page, const char* back_key);
