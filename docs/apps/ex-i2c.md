# Grove 外设

主菜单按键：`e`

外接模块集合：左侧 Grove 的 **I2C**（收音机、NFC、总线扫描）、**UART**（GPS；亦支持 Adv 上 Cap LoRa-1262 GNSS），以及背面 EXT14 的 **SPI**（CC1101）。选择页每页最多 8 项；数字键按当前页从 `1` 编号，字母快捷键**不依赖当前页**即可直达。子应用中 `ESC` / `GO` 回到本集合；在选择页再按一次返回主菜单。外接 [LS027](../hardware/ls027) Memory LCD 从主菜单 `d` 进入，与 CC1101 共用同一组 SPI。

收音机、CC1101、LS027 的芯片说明、接线和驱动 API 集中在 [第三方硬件](/hardware/)。本页子应用：[Radio](../hardware/radio)、[NFC](./nfc)、[GPS](./gps)、[CC1101](../hardware/cc1101)、[I2C 扫描](./i2c)。

## 截图

**选择页**

<div class="shot-row">

![exi2c-hub](/shots/app_exi2c_001.png)

</div>

## 子应用

| 按键 | 子应用 | 总线 | 芯片 | 功能 |
|------|--------|------|------|------|
| `1` / `r` | [RADIO](../hardware/radio) | Grove I2C | TEA5767 / RDA5807M | FM 收音、搜台、电台列表；RDA 另有音量 / RDS |
| `2` / `e` | [EXI2](./i2c) | Grove I2C | 扫描到的任意地址 | 列地址、猜测芯片名与用途 |
| `3` / `n` | [NFC](./nfc) | Grove I2C | ST25R3916（Unit NFC） | 读 / 写 13.56 MHz、NDEF / 历史卡模拟、历史 |
| `4` / `g` | [GPS](./gps) | Grove UART 或 Cap UART | AT6668（Unit / Cap LoRa GNSS） | Live / 速度 / 星图 / 录制；自动探测源 |
| `5` / `c` | [CC1101](../hardware/cc1101) | EXT14 SPI | CC1101 433 MHz 8 针模块 | 探测、监听、短包收发；无模块显示接线 |

## 快捷键

| 按键 | 作用 |
|------|------|
| `1`–`8` | 进入当前页对应子应用 |
| `r` / `e` / `n` / `g` / `c` | 直达 RADIO / EXI2 / NFC / GPS / CC1101 |
| `[` `]` / 方向键 | 选择页翻页（超过 8 项时） |
| `ESC` / `GO` | 子应用 → 选择页 → 主菜单 |
| `h` | 子应用内 Help（选择页无 Help） |

---

## 硬件接口

Cardputer-ADV 对外有两路常用外设口。Grove 集合把它们放在同一个入口，但**协议不同，不能混插电源**。

### 左侧 Grove（Ex_I2C）

屏幕朝自己、键盘在下时，机身左侧 HY2.0-4P 橡胶座。固件里对应 `M5Cardputer.Ex_I2C`。进入相关 App 时会 `Ex_I2C.begin()`（启动阶段只 `setPort`，不 begin 则 Grove 扫描全空）。

| 顺序（上→下） | 针脚 | 作用 |
|---------------|------|------|
| 1 | GND | 地 |
| 2 | 5V | 电源（给 5V 模块） |
| 3 | **G2** | **SDA** |
| 4 | **G1** | **SCL** |

收音机接线见 [Radio](../hardware/radio)。背面 EXT14 上的 SPI 外设见 [CC1101](../hardware/cc1101) 和 [LS027](../hardware/ls027)。

---

## I2C 扫描地址表（仅猜测）

扫描地址 **8–119**（`0x08`–`0x77`）。绿点=表内已知映射，灰点=未知（显示 `--` / `unknown`）。ExI2 表是常见 Grove / Unit **猜测**，不是驱动清单。固件真正驱动的外接芯片主要是 FM、NFC、GPS、CC1101，以及主菜单 [LS027](../hardware/ls027)。

| 地址 | 猜测芯片 | 用途 |
|------|----------|------|
| `0x10` / `0x11` | RDA5807M | radio |
| `0x18` | ES8311 | codec |
| `0x23` | BH1750 | light |
| `0x26` | MiniScale | weight |
| `0x29` | VL53L0X | ToF |
| `0x34` | TCA8418 | keyboard |
| `0x3C` / `0x3D` | SSD1306 | OLED |
| `0x41` | 8Encoder | encoder |
| `0x43` | 8Angle | angle |
| `0x44` | SHT3x | ENV |
| `0x48` | ADS1115 | ADC |
| `0x50` | EEPROM | memory |
| `0x51` | BM8563 | RTC |
| `0x57` | UnitUS | sonar |
| `0x5A` | MLX90614 | NCIR |
| `0x5F` | CardKB | keyboard |
| `0x60` | TEA5767 | radio |
| `0x61` | PbHub | hub |
| `0x68` / `0x69` | BMI270 | IMU |
| `0x70` | QMP6988 | ENV |
| `0x76` / `0x77` | BMP280 | ENV |

板载确认（Hardware Test → InI2）：`0x18` ES8311、`0x34` TCA8418、`0x68` BMI270。

---

## App 层 API

入口约定与其它 App 相同：`enter*` / `leave*` / `update*` / `handle*`，Help 走 `close*` / `is*HelpVisible`。

### `app_ex_i2c`（集合）

```cpp
void enterExI2cApp();
void leaveExI2cApp();
void updateExI2cApp();
void handleExI2cApp(const Keyboard_Class::KeysState& status);
bool handleExI2cBack();          // 子应用内回 hub；已在 hub 返回 false
bool closeExI2cHelp();           // Radio / 扫描 / CC1101 / NFC / GPS Help 委托
bool isExI2cHelpVisible();
bool isExI2cRadioActive();       // 截图 slug
bool isExI2cCc1101Active();
```

`handleExI2cBack()` 在 `main.cpp` 里先于回主菜单调用。离开集合时会停 Radio / 静音总线上的 FM / 停 CC1101 / 停 NFC / 停 GPS。

### `app_i2c_scan`

```cpp
void drawI2cScanApp(m5::I2C_Class& bus, const char* title, bool internal_bus);
void handleI2cScanApp(const String& key, m5::I2C_Class& bus,
                      const char* title, bool internal_bus);
bool closeI2cScanHelp(m5::I2C_Class& bus, const char* title, bool internal_bus);
bool isI2cScanHelpVisible();
void resetI2cScanHelp();
```

Grove 集合传入 `M5Cardputer.Ex_I2C, "ExI2", false`。Hardware Test 的 InI2 / ExI2 共用同一套函数。`drawI2cScanApp` 内部 `bus.scanID(found)`，随后 `silenceFmRadioOnBus(bus)`。

### `m5::I2C_Class`（总线）

全局：`M5Cardputer.Ex_I2C`、`M5Cardputer.In_I2C`。扫描与驱动都走这一层：

| 方法 | 用途 |
|------|------|
| `begin()` | 初始化 Grove / 内部口 |
| `isEnabled()` | 是否已 init |
| `scanID(bool result[120])` / `scanID(addr)` | 扫描或探单个地址 |
| `getSDA()` / `getSCL()` | 当前引脚 |
| `writeRegister*` / `readRegister*` | 寄存器读写 |

底层整理见仓库 `api/M5Unified.md` 的 I2C_Class 一节。

---

## 使用说明

1. 主菜单按 `e` 打开 Grove。暖绿卡片：`1` RADIO、`2` EXI2、`3` NFC、`4` GPS、`5` CC1101。
2. **收音机**：4 pin 成品板插左侧 Grove（G2=SDA、G1=SCL），耳机插模块孔。无芯片显示 `NO MOD`。操作见 [Radio](../hardware/radio)。
3. **扫描**：插上外设后进 EXI2，或 Hardware Test `8`。`r` 再扫。扫 FM 地址可能短暂出声，扫完会 mute + standby。
4. **NFC**：Unit NFC（ST25R3916）插左侧 Grove。见 [NFC](./nfc)。
5. **GPS**：Grove AT6668 Unit，或 Adv + Cap LoRa-1262 GNSS；进入时自动探测。见 [GPS](./gps)。
6. **CC1101**：另购 433 MHz SPI 8 针模块，按模块脚 1–8 接到后 14 口对应针号；VCC 必须 3.3 V。无模块时先看接线页。见 [CC1101](../hardware/cc1101)。
7. 退出子应用或整个集合时，FM / NFC / GPS / CC1101 会停总线或关串口，避免占口。LS027 见主菜单 `d`。
