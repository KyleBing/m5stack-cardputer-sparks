# Radio 收音机

进入方式：主菜单 `e` → [Grove](../apps/ex-i2c) `1` / `r`

左侧 Grove 上的 FM 收音机。买现成 **TEA5767** 或 **RDA5807M** 四针模块即可（I2C `0x60` 或 `0x10`/`0x11`），共用一套界面。声音从**模块耳机孔**输出。芯片参数与驱动 API 见本页末尾。

进入后探测左侧 Grove（Ex_I2C）。无芯片时显示 `NO MOD`。有已存电台时先落到第一台。系统已对时则主界面左侧上台号、下 `HH:MM`。Help 末页有 Cardputer-ADV 左侧 Grove 引脚图。

## 截图

**播放 / 无模块 / 电台列表**

<div class="shot-row">

![radio-playing](/shots/app_radio_playing.png)
![radio-no-module](/shots/app_radio_no_module.png)
![radio-stations](/shots/app_radio_station_list.png)

</div>

## 模块与接线

买**现成的 4 pin 成品板**即可，TEA5767 和 RDA5807M 都不用自己焊。淘宝 / 模块店搜 `TEA5767` 或 `RDA5807M`，选已经引出 **SDA / SCL / VCC / GND** 四针、板上带 3.5 mm 耳机孔的那种，杜邦线或 Grove 转接线插上就能用。

不要买需要自己焊排针、天线或音频座的裸板。

<figure class="wire-fig">
  <img src="https://github.com/user-attachments/assets/5c786f9f-5b91-4530-8fc8-e2a668969ba1" width="1500" height="1000" loading="lazy" alt="Cardputer-ADV 连接收音机模块并播放 89.8 MHz">
  <figcaption>实物接法：左下角的收音机模块接到左侧 Grove 口。照片里另外用功放板和小喇叭外放，直接把 3.5 mm 有线耳机或有源音箱插到模块耳机孔也可以。</figcaption>
</figure>

下图是 Cardputer-ADV 左侧 Grove 口的正视图：**屏幕朝上，正对机身左侧的插孔**，从左到右依次是 GND、5V、G2、G1。旁边的拨动开关要拨到 **5VOUT**，Grove 口才会给模块供电。

<figure class="wire-fig">
  <img src="/diagrams/radio-wire.svg" width="800" height="650" alt="收音机接线：Grove 正视图与模块 4 针">
  <figcaption>线色对应标准 Grove 线。模块上的针脚按丝印名称对接，图中的排列只是示意。</figcaption>
</figure>

### 用哪一个口

插到机身**左侧 Grove**（HY2.0-4P），不要用背面 EXT。屏幕朝自己、键盘在下时，左侧那颗 4 针橡胶座就是 **Ex_I2C**。从上到下：

| 顺序（上→下） | 针脚 | 作用 |
|---------------|------|------|
| 1 | GND | 地 |
| 2 | 5V | 电源 |
| 3 | **G2** | **SDA** |
| 4 | **G1** | **SCL** |

### 四针对接

模块四针顺序因商家而异，按丝印**信号名**对到左侧 Grove，不要按从左到右硬数：

| 模块 4 pin | 左侧 Grove |
|------------|------------|
| **SDA** | **G2** |
| **SCL** | **G1** |
| **VCC** / VDD | **5V** |
| **GND** | **GND** |

耳机插模块自带的 3.5 mm 孔，声音不走机身喇叭，也**不支持 AirPods / 蓝牙耳机**。很多模块把耳机线当天线，请用有线 3.5 mm 耳机或音箱。接好后 [ExI2C](../apps/i2c) 应看到 TEA5767 `0x60`，或 RDA5807M `0x10` / `0x11`。

> TEA5767 没有芯片音量，用耳机旋钮；RDA5807M 用主界面 `-=`（信号条旁 5×3 黄格）或 Tuner → Volume。

## 快捷键

完整说明见 `h` Help（多页）。

| 按键 | 作用 |
|------|------|
| `h` | Help |
| `←` `→` | 搜台（前一台 / 后一台信号）；同向再按停止 |
| `↑` `↓` | 频率微调 |
| `-` `=` | RDA：音量 · TEA：步进调谐 |
| `[` `]` | 上一 / 下一已存电台 |
| `a` | 自动搜台并保存 |
| `m` / `o` | 静音 / 强制单声道 |
| `s` / **BtnA** | 息屏；任意键或再按 BtnA 唤醒 |
| `l` | 电台列表 |
| `t` | 打开 / 关闭 Tuner |
| `i` | RDS 信息（仅 RDA） |
| `1`–`0` | 跳到对应电台槽 |

主界面无操作约 **30s** 后自动息屏（续播）；Help / 列表 / Tuner / 搜台中不自动灭屏。

电台列表内：方向键选择，`Enter` 调谐并退出，`r` 改名，`n` 添加当前频率，`d` / Backspace 删除，`c` 清空全部并保存，`p` 置顶。

## Tuner

主界面按 **`t`** 打开 Tuner（设置列表），再按 `t` 或 `ESC` 关回播放页。改动会立刻写入芯片并保存。

| 按键 | 作用 |
|------|------|
| ↑ ↓ / `;` `.` 等 | 上下选一项 |
| Tab / Shift+Tab | 下一项 / 上一项 |
| `Enter` / `Space` / `=` | 下一项取值 |
| `-` | 上一项取值 |
| `t` | 关闭 Tuner |
| `h` | Tuner Help |

### TEA5767 各项

| 项 | 取值 | 说明 |
|----|------|------|
| Band | Europe / Japan | Europe 87.5–108 MHz；Japan 76–91 MHz |
| De-emphasis | 50 us / 75 us | 去加重：欧日 50µs，北美 75µs |
| Seek mode | Software / Hardware | Software=软件步进搜台；Hardware=芯片硬件搜台 |
| Seek stop | Low / Mid / High | 硬件搜台停台门限（信号越严越不容易停） |
| Injection | High / Low | 本振注入边；串台时可换一边 |
| Soft mute | On / Off | 弱台软静音 |
| High cut | On / Off | 弱台削高音降噪 |
| Noise cancel | On / Off | 立体声噪声抑制 |
| Channel mute | Off / Left / Right | 静音左或右声道 |

### RDA5807M 各项

比 TEA 多频段、步进、音量和电台数据：

| 项 | 取值 | 说明 |
|----|------|------|
| Band | 87-108 / 76-91 / 76-108 / 65-76 / 50-76 | 对应欧 / 日 / 宽 / 东欧 / 低端频段 |
| Step | 100 kHz / 200 kHz / 50 kHz / 25 kHz | 调谐步进 |
| De-emphasis | 50 us / 75 us | 同上 |
| Seek mode | Software / Hardware | 同上 |
| Seek threshold | 0–15 | 硬件搜台 SNR 门限（默认 2；越大越严。停台后还会校验有效台） |
| Seek wrap | On / Off | 搜到频段尽头是否绕回 |
| Volume | 0–15 | 芯片音量 |
| Bass boost | On / Off | 低音增强 |
| Soft mute | On / Off | 弱台软静音 |
| Soft blend | On / Off | 弱立体声混成单声道 |
| Radio data | On / Off | 欧洲电台数据（RDS） |
| US radio data | On / Off | 北美电台数据（RBDS） |
| Auto freq | On / Off | 自动频率控制，一般保持 On |

主界面 `i` 可看电台数据（站名 / 电台文本等），仅 RDA 有效。

## 使用说明

1. 把现成 4 pin 模块插到**左侧 Grove**（G2=SDA、G1=SCL），耳机插模块孔。  
2. 主菜单按 `e`，再按 `r` 进入。有已存电台时先落到第一台；没有则停在频段中间。顶栏显示芯片名；刻度盘绿点=已存电台，青点=当前电台。  
3. 方向键搜台，或 `a` 自动扫描；`l` 管理电台。  
4. 按 `t` 进 Tuner 改频段 / 搜台方式（见上表）。  
5. 退出 App 时芯片 standby，省电。

## 芯片说明

### TEA5767（FM）

| 项 | 值 |
|----|----|
| 总线 | I2C，地址 **`0x60`** |
| 口 | 优先 Grove G2/G1，其次 In_I2C G8/G9 |
| 频率单位 | 0.01 MHz（`9850` = 98.50 MHz） |
| 频段 | 欧带 87.50–108.00 MHz；日带 76.00–91.00 MHz |
| 步进 | 0.10 MHz |
| 音量 | 芯片无音量寄存器，用耳机旋钮 |
| 探测 | `scanID(0x60)`；写 5 字节寄存器组 |
| 源码 | `include/tea5767.h`、`src/tea5767.cpp` |

功能：调谐、静音、强制单声道、软静音、弱台削高音（HCC）、立体声噪声抑制（SNC）、去加重 50/75 µs、本振高/低边注入（HLSI）、硬件搜台（SM/SUD/SSL）、左右声道静音、standby。电平 ADC 只在写寄存器后更新，界面会周期性 `kickAdc()`。

### RDA5807M（FM + RDS）

| 项 | 值 |
|----|----|
| 总线 | I2C；顺序地址 **`0x10`**，随机地址 **`0x11`** |
| 口 | 同 TEA5767 |
| 频率单位 | 0.01 MHz |
| 频段 | 87–108 / 76–91 / 76–108 / 65–76 / 50–76 MHz |
| 步进 | 25 / 50 / 100 / 200 kHz |
| 音量 | 芯片 0–15 |
| 探测 | 读寄存器 `0x00`，芯片 ID 高字节为 `0x58` |
| 源码 | `include/rda5807m.h`、`src/rda5807m.cpp` |

功能：调谐 / 硬件搜台、静音、高阻输出、低音增强、软静音、弱立体声混单声道、AFC、RDS/RBDS（站名 PS、电台文本 RT、时钟 CT、备选频率 AF）、可选 I2S。I2C 扫描写探测可能误开射频，扫完会 `silence()`：写 `0x02 = 0`（ENABLE=0、音频高阻）。

`FmTuner::begin()` **先探 RDA，再探 TEA**。两颗同时在线时走 RDA。

备用：Grove 上探测不到 FM 芯片时，Radio 会再试 `M5Cardputer.In_I2C`（EXT 排针 **G8=SDA / G9=SCL**）。

## 源码 API

### `app_radio`

```cpp
void enterRadioApp();
void leaveRadioApp();
void silenceFmRadioOnBus(m5::I2C_Class& bus); // 扫描写探测后 mute + standby
void updateRadioApp();
void handleRadioApp(const Keyboard_Class::KeysState& status);
bool closeRadioHelp();
bool closeRadioStations();
bool closeRadioSeek();
bool isRadioHelpVisible();
```

## 驱动 API

Radio App 经 `FmTuner` 门面调用两颗 FM 芯片；芯片专属能力仍从 `tea()` / `rda()` 取出。频率一律 **0.01 MHz**。

### `FmTuner`（`include/fm_tuner.h`）

```cpp
bool begin(m5::I2C_Class& bus);          // RDA → TEA
void detach();
static void silenceIfPresent(m5::I2C_Class& bus);

Chip chip() const;                       // None / Tea5767 / Rda5807m
bool isRda() const;
const char* chipName() const;

uint16_t freqMin() const;
uint16_t freqMax() const;
uint16_t freqStep() const;
void setFrequency(uint16_t freq_centi, bool wait_settle = true);
bool readStatus(Status& out);            // RSSI 统一到 0–15
void refreshSignal();                    // TEA：kickAdc

void setMute(bool on);
void setMono(bool on);
void setStandby(bool on);
void startSearch(bool up);
void abortSearch();

Tea5767& tea();
Rda5807m& rda();
```

`Status`：`freq_centi`、`rssi`（0–15）、`raw_rssi`、`quality`、`stereo`、`ready`、`band_limit`、`valid_station`、`rds_ready` / `rds_synced`。

TEA 专属 setter（RDA 模式下不写寄存器）：`setJapanBand`、`setDeemphasis75`、`setHighSideInjection`、`setSoftMute`、`setHighCut`、`setStereoNoiseCancel`、`setSeekStop`、`setChannelMute`。

### `Tea5767`

```cpp
bool begin(m5::I2C_Class& bus);
bool probe() const;
bool silence(m5::I2C_Class& bus);

void setFrequency(uint16_t freq_centi, bool wait_settle = true);
uint16_t getFrequency();
bool readStatus(Status& out);
void kickAdc();
void startSearch(bool up);
void abortSearch();

void setMute(bool on);
void setMono(bool on);
void setSoftMute(bool on);
void setHighCut(bool on);
void setStereoNoiseCancel(bool on);
void setJapanBand(bool on);
void setDeemphasis75(bool on);
void setHighSideInjection(bool on);
void setSeekStop(SeekStop level);     // Low / Mid / High
void setChannelMute(ChannelMute ch);  // Off / Left / Right
void setStandby(bool on);
void setPort1(bool high);
void setPort2(bool high);
```

### `Rda5807m`

```cpp
bool begin(m5::I2C_Class& bus, bool reset = true);
bool probe(uint16_t* chip_id = nullptr);
bool initialize();
bool softReset();
bool silence(m5::I2C_Class& bus);
bool setStandby(bool standby);

bool setBand(Band band);
bool setSpacing(Spacing spacing);
bool setFrequency(uint16_t freq_centi, bool wait = true, uint32_t timeout_ms = 500);
bool startTune(uint16_t freq_centi);
bool pollTune(Status* status = nullptr);
bool startSeek(bool up);
bool abortSeek();
bool waitSeek(uint32_t timeout_ms = 5000, Status* status = nullptr);

bool setMute(bool mute);
bool setMono(bool mono);
bool setHighZ(bool high_z);
bool setVolume(uint8_t volume);          // 0–15
bool setBass(bool enabled);
bool setDeemphasis50(bool use_50us);
bool setSoftMute(bool enabled);
bool setSoftBlend(bool enabled);
bool setAfc(bool enabled);
bool setSeekThreshold(uint8_t threshold);
bool setSeekWrap(bool wrap);
bool setRds(bool enabled);
bool setRbds(bool enabled);
bool pollRds(RdsGroup* group = nullptr);

const char* programService() const;      // PS
const char* radioText() const;           // RT
uint16_t programId() const;              // PI
```

诊断：`readRegister` / `writeRegister` 仅公开寄存器，写限制在 `0x02`–`0x08`。
