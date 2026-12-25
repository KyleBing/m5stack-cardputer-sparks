# LS027B7DH01A Memory LCD

Sharp **LS027B7DH01A**（常见商品名写成 “LCD TFT 2.7" 400×240”）是 **2.7 寸单色 Memory LCD**：反光、无背光、像素内 1 bit 内存。它不是机身那块 1.14" ST7789 彩屏，也不能直接当普通 SPI TFT 用。

Sparks 固件用 [LS027 App](../apps/ls027) 点亮这块屏：主菜单 `e` → Grove `6` / `l`。机身仍显示状态；外接玻璃出测试图。本文覆盖硬件：转接板、接到 Cardputer-ADV，以及做到自己 PCB 上的接法。

## 要不要额外电路

Cardputer-ADV 上，**电源和 3.3 V 逻辑基本够用**，不必再做升压、降压或专用驱动芯片。

| 项目 | 结论 |
|------|------|
| 供电 | 面板 **VDD / VDDA 必须 4.8–5.5 V**。ADV 的 EXT **#6 5VOUT** 和 Grove 红线都是约 5 V，可直接给屏 |
| 逻辑电平 | SCLK / SI / SCS / DISP / EXTCOMIN 的 VIH 最低 **2.7 V**，ESP32-S3 的 3.3 V 可直连 |
| 电平转换 | 一般不需要。规格书 VIL 上限很严（约 0.15 V）；多数 3.3 V MCU 直连仍能用，画面异常再加转换 |
| 去耦 | 建议加，不是驱动电路：DISP–GND **0.1 µF**，VDDA–GND **≥0.1 µF**，VDD–GND **≥1 µF** |
| 转接 | 裸屏是 **0.5 mm 10P FPC**，必须配 FPC 座转到 2.54 mm。这是机械件，不是电路 |
| 升压 | Cardputer-ADV **不需要**。面板耗电极低（约 50–350 µW）。只有主板没有 5 V、只剩 3.3 V / 锂电池时才加 5 V 升压 |

Adafruit / Kuzyatech 成品转接板已经带 5 V 升压、FPC 座和电平处理。自己只有 **FPC 转 2.54 mm 转接板**时，按下面裸屏接法即可。

原版 Cardputer 只有 Grove 的 G1/G2，脚不够，不适合直接接这块屏。下面按 **Cardputer-ADV 背面 EXT 2.54-14P** 来接。

## 裸屏 10 针

<figure class="wire-fig">
  <img src="/diagrams/ls027-fpc.svg" alt="LS027B7DH01A 十针 FPC 定义">
  <figcaption>裸屏 10 针 FPC。脚 1 是 SCLK。转接板丝印若左右相反，用通断确认，不要按“从左到右”猜。</figcaption>
</figure>

### 显示面朝上、排线朝下时怎么数

规格书脚号按**背面**标注。自己拿屏时用这个姿势：**显示面朝上，排线朝下，眼睛看着屏幕**。这时左右与背面图相反：

```
屏幕（显示面朝你）
        ┌─────────────────────┐
        │                     │
        └──────────┬──────────┘
                   │ 排线朝下
     左  10  9  8  7  6  5  4  3  2  1  右
         VSSA VSS EXTMODE VDD VDDA DISP EXTCOMIN SCS SI SCLK
```

- **左边是脚 10（VSSA / 模拟地）**
- **右边是脚 1（SCLK）**
- 从左到右：`10 → 9 → 8 → 7 → 6 → 5 → 4 → 3 → 2 → 1`

金手指在排线背面。把整块屏翻过来、背面朝你、排线仍朝下时：左边是脚 1，右边是脚 10。只把排线翻过来看金手指、屏还朝上，左右又会对调一次，所以先固定姿势再数。

插好转接板后，以屏幕这一侧数出来的脚为准，再用万用表通断对到转接板焊盘。不要按转接板丝印从左到右猜。

FPC 脚号 1 到 10：

| 脚 | 名称 | 作用 |
|----|------|------|
| 1 | SCLK | SPI 时钟 |
| 2 | SI | SPI 数据（只写，无 MISO） |
| 3 | SCS | 片选，**高电平有效**（和普通 SPI 相反） |
| 4 | EXTCOMIN | 外部 COM 翻转 |
| 5 | DISP | 高=显示，低=全白但内存保留 |
| 6 | VDDA | 模拟电源 5 V |
| 7 | VDD | 数字电源 5 V |
| 8 | EXTMODE | COM 模式选择 |
| 9 | VSS | 逻辑地 |
| 10 | VSSA | 模拟地 |

`EXTMODE`：

- **L**：接到 GND。COM 翻转走串行帧里的 VCOM 位，脚最少，适合原型。
- **H**：接到 VDD（5 V）。COM 由 `EXTCOMIN` 外部脉冲翻转，适合自己 PCB / 长时间不刷新的产品。

规格要求 COM 必须周期性翻转，否则液晶会劣化。

## 转接板先核对

<figure class="wire-fig">
  <img src="/diagrams/ls027-adapter.svg" alt="裸屏经 FPC 转接板接到 Cardputer-ADV">
  <figcaption>原型接法：屏 → 0.5 mm FPC 转接板 → 杜邦线 → 背面 EXT14。便宜转接板通常没有升压。</figcaption>
</figure>

多数 **10P / 0.5 mm FPC 转 2.54 mm** 板只是 1:1 引出，没有升压和电平转换。插屏前先对这三项：

1. **间距必须是 0.5 mm，10 针**。0.3 mm / 1.0 mm 都插不进这块屏。
2. **接点方向要和 FPC 金手指一致**。金手指向下用下接触座，向上用上接触座；方向反了会全无显示。上下接触的座最省事。
3. **先断电再插拔 FPC**。用万用表蜂鸣档确认：转接板标号 `1` 应通到屏的 `SCLK` 那一侧，`10` 应通到 `VSSA`。丝印左右反了就按通断对，不要按“从左到右”猜。

## 用转接板接到 Cardputer-ADV

原型阶段用 **EXTMODE = GND** 的最简接法。电源用背面 **#6 5VOUT**，地用 **#4 GND**。**#2 5VIN** 是机器供电输入，不要从这里取电。

后 14 口朝向与 CC1101 接线页相同：**后盖朝上，上排偶数针，左 #14 / 右 #2**。针号仍按官方 Cap-Bus。

<figure class="wire-fig">
  <img src="/diagrams/ls027-map.svg" alt="LS027 转接板到 Cardputer-ADV 的接线对照">
  <figcaption>原型最简接法（EXTMODE=L）。转接板焊盘 N = 屏 FPC 脚 N。电源用 #6 5VOUT，不要用 #2 5VIN。</figcaption>
</figure>

<figure class="wire-fig">
  <img src="/diagrams/ls027-ext14.svg" alt="LS027 在背面 EXT14 上占用的针脚">
  <figcaption>背面 EXT14。绿=SPI，黄=5 V，白=GND，橙=DISP，青=EXTMODE=H 时可选的 COM 脚。</figcaption>
</figure>


| 转接板 | 后 14 口 | Cardputer | 说明 |
|--------|----------|-----------|------|
| `SCLK` | **#7** | **G40** | SPI 时钟，与 microSD 共用 |
| `SI` | **#9** | **G14** | SPI 数据，与 microSD 共用 |
| `SCS` | **#13** | **G5** | 片选；不要用 SD 的 G12。插着 Cap 时 G5 可能已被占用，改接到空闲 GPIO |
| `EXTCOMIN` | **#4** | GND | EXTMODE=L 时可接地 |
| `DISP` | — | 3.3 V 或 **#5 G6** | 常亮也可接到 5 V；EXT14 **没有** 3.3 V 针 |
| `VDDA` | **#6** | 5VOUT | 模拟 5 V |
| `VDD` | **#6** | 5VOUT | 数字 5 V |
| `EXTMODE` | **#4** | GND | 串行 COM |
| `VSS` | **#4** | GND | 逻辑地 |
| `VSSA` | **#4** | GND | 模拟地 |

```
LS027B7DH01A          Cardputer-ADV EXT14
─────────────────────────────────────────
1  SCLK     ───────   #7   G40
2  SI       ───────   #9   G14
3  SCS      ───────   #13  G5
4  EXTCOMIN ───────   GND
5  DISP     ───────   3.3 V 或 G6（#5）；常亮也可接到 5 V
6  VDDA     ───────   #6   5VOUT
7  VDD      ───────   #6   5VOUT
8  EXTMODE  ───────   GND
9  VSS      ───────   #4   GND
10 VSSA     ───────   #4   GND
```

接线注意：

- **不要把 5 V 接到 SCLK / SI / SCS**。这些脚用 3.3 V 逻辑。
- `DISP` 规格允许接到 VDD（5 V）；更稳妥是 3.3 V，或用 G6 控制开关。
- `MISO` / G39 这块屏用不到。
- 杜邦线尽量短。原型可以先不加电容；若闪、花、对比度不稳，在转接板的 `VDD` / `VDDA` 对地各并一颗电容再试。
- SPI 与 microSD 共用 G40 / G14，片选必须分开。CC1101 当前固件占用 **G13**，G5 只作可选 GDO2。这块屏原型用 **G5** 当 `SCS`。Cap 模块通常占用 EXT **G5** 作片选，插着 Cap 时改用其他空闲 GPIO。

更稳的 COM 做法是 **EXTMODE=H**：`EXTMODE` 接到 VDD（5 V），`EXTCOMIN` 接到空闲 GPIO（如 **#3 G4**），固件约 1 Hz 翻转。

## 自己 PCB 上要放什么

主板如果已经有 **稳定 4.8–5.5 V**（USB 5 V、升压后的 5 V 都可以），这块屏**不需要**再加驱动 IC、电平转换或独立电源模块。需要落到板上的是连接器、去耦和几根绑线。

<figure class="wire-fig">
  <img src="/diagrams/ls027-pcb.svg" alt="LS027 自绘 PCB 网络">
  <figcaption>自己 PCB 建议网络。主板已有 5 V 时不必再加升压或驱动芯片；除 EXTMODE 绑高外，信号保持 3.3 V。</figcaption>
</figure>

建议原理图：

```
MCU 3.3 V SPI                 LS027B7DH01A
SCLK  --------------------->  1 SCLK
MOSI  --------------------->  2 SI
GPIO  --------------------->  3 SCS      下拉 10 kΩ 到 GND
GPIO / 1 Hz PWM ----------->  4 EXTCOMIN
GPIO  --------------------->  5 DISP     下拉 10 kΩ，C1 0.1 µF 到 GND
5 V   --------------------->  6 VDDA     C2 ≥0.1 µF 到 GND
5 V   --------------------->  7 VDD      C3 ≥1 µF 到 GND
5 V   --------------------->  8 EXTMODE  产品建议绑高
GND   --------------------->  9 VSS
GND   ---------------------> 10 VSSA
```

| 电容 | 位置 | 推荐 |
|------|------|------|
| C1 | DISP–VSS | 0.1 µF 陶瓷 |
| C2 | VDDA–VSS | ≥0.1 µF 陶瓷 |
| C3 | VDD–VSS | ≥1 µF 陶瓷 |

要点：

- **只在主板没有 5 V、只有 3.3 V / 锂电池时**，才加一颗 5 V 升压。屏平均功耗只有几十到几百 µW，小电流电荷泵就够；升压输出仍要落在 4.8–5.5 V。
- 信号是 3.3 V 即可，**不要把 5 V 接到 SCLK / SI / SCS / DISP / EXTCOMIN**。`EXTMODE` 绑高时接到 VDD（5 V）是对的。
- 自己 PCB 建议改用 **EXTMODE = 5 V**，由 MCU 给 `EXTCOMIN` 约 **1 Hz** 脉冲。这样即使画面长时间不刷新，COM 也会翻转。
- `SCS`、`DISP` 加下拉，避免 MCU 复位期间屏脚浮空。`SCS` 空闲为低。
- `VDD`、`VDDA` 上电要同时，或 `VDD` 先上；电容放在连接器旁边。
- 上电顺序：先 5 V → 清屏 → 再拉高 `DISP`。

## 连接器和结构

规格书推荐的 10P / 0.5 mm 座：

| 型号 | 接点 |
|------|------|
| Hirose **FH34SRJ-10S-0.5SH** | 上下接触 |
| Panasonic **AYF531035** | 上下接触 |
| SMK **CFP-4510-0150F** | 上接触 |
| SMK **CFP-4610-0150F** | 下接触 |

画板时以 **屏金手指朝向** 选上/下接触，或者直接用上下接触座。FPC 从玻璃边 **0.8–6 mm** 处弯，内径 ≥ **R0.45**，不要折向正面偏光片，也不要让壳体碰到 FPC 端面的金属边。屏四周驱动电路要遮光，玻璃不要被螺丝或外壳压弯。

## 驱动时要注意

固件驱动按下面做（LS027 App 已实现）：

1. **SPI Mode 0，LSB first，时钟 ≤ 2 MHz**。
2. **SCS 空闲为低，传输时拉高**。硬件 SPI 默认 CS 低有效，软件里应手动控制片选脚。
3. 屏是只写的，MCU 里要有 **400×240 / 8 = 12 KB** 帧缓冲。ESP32-S3 没问题。
4. 无背光，靠环境光反射阅读；暗处要外加照明。
5. 若同时插 microSD 或 CC1101，注意共用 SPI，CS 不能冲突。

操作见 [LS027 App](../apps/ls027)。参考：[Sharp 规格书摘要](https://www.panelook.com/LS027B7DH01A_Sharp_2.7_LCM_overview_40250.html)、[Cardputer-ADV 引脚](https://docs.m5stack.com/en/core/Cardputer-Adv)。EXT14 上 CC1101 的 SPI 占用见 [CC1101](/apps/cc1101)。
