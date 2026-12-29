# 功能目录

按主菜单分类浏览。每个 App 文档均包含：**简介与截图**、**快捷键**、**使用说明**。

截图命名：`docs/public/shots/app_{app}_{子功能}.png`（实拍自设备 `Fn+s`）。全部实拍见 [截图总览](/apps/shots)（无侧栏宽页）。

## 基础操作

多数界面共用下列按键；各 App 专属键见对应文档。更完整说明见 [全局快捷键](/guide/shortcuts)。

| 按键 | 作用 |
|------|------|
| 字母键 | 主菜单进入对应 App |
| `ESC` / `GO`（侧键） | 返回主菜单；Help 打开时先关闭 Help |
| `h` | 任意界面打开 / 关闭 Help |
| `;` `,` / ↑ / ← | 上一页 |
| `.` `/` / ↓ / → | 下一页 |
| `[` `]` | 部分列表 / 宫格翻页 |
| `Fn` + `s` | 截图 |

例外：[Keyboard](./hid-keyboard) 把 `` ` `` 发给主机 Esc，退出用 **长按 BtnGO**；Help 为 `Fn` + `h`，避免误发给主机。

## 主菜单

更多说明见 [入门 · 主菜单](/guide/getting-started#主菜单)。



<div class="shot-row">

![menu-001](/shots/app_menu_001.png)
![menu-002](/shots/app_menu_002.png)
![menu-003](/shots/app_menu_003.png)

</div>

## 智能家居

| 键 | App | 说明 |
|----|-----|------|
| `m` | [Mijia](./mijia) | 米家局域网内控制 |
| — | [获取设备 Token](./mijia-token) | 用云端工具导出 token / ble.key，转成 `config.json` 格式 |
| `x` | [Infrared](./infrared) | TV / AC 红外遥控（GPIO44） |
| `n` | [AC Auto](./ac-auto) | BLE 温湿度触发红外开关空调 |

## 网络与配置

| 键 | App | 说明 |
|----|-----|------|
| `u` | [Config](./config) | 通过 AP、LAN 局域网 web 配置固件配置 config.json |
| `w` | [WiFi](./wifi) | 连接、扫描、切换已保存 wifi（最多 5 条） |

## 时间与电源

| 键 | App | 说明 |
|----|-----|------|
| `t` | [Time](./time) | 钟表功能，系统运行时长 / 时钟 / 倒计时 / 秒表 |
| `a` | [Calendar](./calendar) | 单月日历网格，翻月 / 翻年，今日高亮 |
| `p` | [Battery](./battery) | 实时电量，过去12小时的电量变化图表 |
| `s` | [Sleep](./sleep) | 进入浅睡 / 深睡 |

## 效率工具

| 键 | App | 说明 |
|----|-----|------|
| `c` | [Cursor](./cursor) | Cursor 用量摘要、日、星期、月用量图表 |
| `k` | [Keyboard](./hid-keyboard) | USB / BLE HID 键盘 |
| `j` | [Morse](./morse) | 摩斯电码发声、点划高亮与实时波形 |

## 系统与信息

| 键 | App | 说明 |
|----|-----|------|
| `o` | [Options](./options) | 系统层面的配置，屏幕亮度、声音、时间、红外 |
| `i` | [Info](./info) | 查看 内存 / 存储 / 芯片 / 固件 / 网络 / 运行信息 |
| `v` | [Version](./version) | 版本 关于 |

## 硬件调试与演示

| 键 | App | 说明 |
|----|-----|------|
| `e` | [Grove](./ex-i2c) | [NFC](./nfc)、[GPS](./gps)、ExI2 扫描；Radio 与 CC1101 见下方第三方硬件 |
| `g` | [Mini Games](./mini-games) | [硬币](./coin-toss)、[双摆](./double-pendulum)、[抽奖轮](./prize-wheel)、[Dice](./dice)、[牛顿摆](./newton-cradle)、[Neon FX](./neon-fx)、[曲线](./curves)、[扫雷](./minesweeper)、[贪吃蛇](./snake)、[生命游戏](./conway-life)、[代码雨](./matrix)、[丝波](./wave)、[粒子时钟](./particle-clock)、[利萨茹](./lissa) |
| `h` | [Hardware Test](./hardware-test) | [Display](./display)、[IMU](./imu)、[Font](./font)、[Icons](./icons)、[LED](./rgb-led)、[BLE](./ble)、[I2C](./i2c)、第 2 页 [Mic](./mic) |

<div class="shot-row">

![exi2c-hub](/shots/app_exi2c_001.png)
![nfc-main](/shots/exi2c_nfc_main_menu.png)
![gps-live](/shots/app_exi2c_gps_live.png)

</div>

## 第三方硬件

外接模块的选购、接线与使用，详见 [第三方硬件总览](/hardware/)。

| 键 | App | 说明 |
|----|-----|------|
| `e` → `r` | [Radio](/hardware/radio) | Grove FM 收音机（TEA5767 / RDA5807M） |
| `e` → `c` | [CC1101](/hardware/cc1101) | EXT14 上的 433 MHz SPI 数传模块 |
| `d` | [LS027](../hardware/ls027) | 外接 2.7" Memory LCD：测试图、字体、点阵时钟、秒表、倒计时 |
| — | [LS027 硬件说明](/hardware/ls027-memory-lcd) | FPC 转接板、正序 / 反序接线、自绘 PCB |
