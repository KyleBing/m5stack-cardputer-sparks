# 第三方硬件

这里汇总固件支持的第三方外接模块，包括选购、接线和用法。M5Stack 官方的 [NFC](../apps/nfc) 和 [GPS](../apps/gps) 仍在 [Grove 外设](../apps/ex-i2c) 下。

| 硬件 | 接口与供电 | 进入方式 | 用途 |
|---|---|---|---|
| [Radio 收音机](./radio)（TEA5767 / RDA5807M） | 左侧 Grove，I2C，5 V | `e`&nbsp;→&nbsp;`r` | FM 收音、自动搜台，RDA5807M 支持 RDS |
| [CC1101 数传](./cc1101) | 背面 EXT14，SPI，**3.3 V**，需外接降压 | `e`&nbsp;→&nbsp;`c` | 433 MHz 短包收发 |
| [LS027 Memory LCD](./ls027) | 背面 EXT14，SPI，5 V（#6 5VOUT） | `d` | 2.7" 400×240 单色屏，显示时钟、秒表、倒计时 |

LS027 的转接板选型、[反序接线](./ls027-memory-lcd#reversed-wiring)和自绘 PCB 见 [LS027 硬件说明](./ls027-memory-lcd)。

## 接线前注意

- 先断电再接线或拔线。
- EXT14 是 Cardputer-ADV 顶部边缘的 14 针接口。
- EXT14 和左侧 Grove 都只提供 5 V。**CC1101 必须经降压接到 3.3 V**，不能直接接 5 V。
- 给模块取电用 EXT14 **#6 5VOUT**，不要用 **#2 5VIN**。
- CC1101 和 LS027 共用 G40 / G14 / G5，一次只接其中一个。
