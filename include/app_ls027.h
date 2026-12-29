#pragma once

#include "M5Cardputer.h"

// Sharp LS027B7DH01A 2.7" 400×240 Memory LCD（EXT14 SPI，Adafruit SharpMem）
void enterLs027App();
void leaveLs027App();
void updateLs027App();
// 离开 App 后仍周期性翻转 VCOM，避免液晶加电后直流偏置
void pollLs027Vcom();
void handleLs027App(const Keyboard_Class::KeysState& status);
// Help 打开时 ESC/BtnGO 关闭 Help（等同按 h）
bool closeLs027Help();
bool isLs027HelpVisible();
// 接线页先回点亮页；已在主界面返回 false
bool handleLs027Back();
// 截图功能名：wire / help / fonts / px-stopwatch / px-timer / px-clock / test
void getLs027ShotFeature(char* out, size_t out_len);
// 无按键 10s 后机身自带屏息屏
bool isLs027DisplayBlanked();
// 秒表快刷中：主循环不要再 delay，尽量抬高毫秒刷新
bool isLs027StopwatchActive();
