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
// 外接屏工作期间机身自带屏保持关闭
bool isLs027DisplayBlanked();
// 截图改取外接屏画面（400x240）；外接屏未工作时返回 false
static constexpr int LS027_SHOT_W = 400;
static constexpr int LS027_SHOT_H = 240;
bool readLs027ShotRow(int y, uint8_t* rgb);
void showLs027ShotFeedback(bool ok);
// 时钟页省电等待：light sleep 到下一秒或有按键；不在时钟页返回 false
bool idleLs027Clock();
// 秒表快刷中：主循环不要再 delay，尽量抬高毫秒刷新
bool isLs027StopwatchActive();
