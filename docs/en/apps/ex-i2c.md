# Grove

Main menu key: `e`

External-module shelf: **I2C** (FM radio, NFC, bus scan) and **UART** (GPS; also Cap LoRa-1262 GNSS on Adv) on the left Grove / Cap bus, plus **SPI** CC1101 on rear EXT14. Up to 8 cards per page; number keys restart at `1` on the current page; letter shortcuts work **from any page**. `ESC` / `GO` returns a child to this shelf; press again on the shelf to return to the main menu. The [LS027](../hardware/ls027) memory LCD opens from main menu `d` and shares that SPI bus with CC1101.

Chip notes, wiring, and driver APIs for the radio, CC1101, and LS027 live in [Third-party Hardware](/en/hardware/). Children on this shelf: [Radio](../hardware/radio), [NFC](./nfc), [GPS](./gps), [CC1101](../hardware/cc1101), [I2C Scan](./i2c).

## Screenshots

**Shelf**

<div class="shot-row">

![exi2c-hub](/shots/app_exi2c_001.png)

</div>

## Children

| Key | Child | Bus | Chip | Role |
|-----|-------|-----|------|------|
| `1` / `r` | [RADIO](../hardware/radio) | Grove I2C | TEA5767 / RDA5807M | FM, seek, station list; RDA also has volume / RDS |
| `2` / `e` | [EXI2](./i2c) | Grove I2C | any ACK | List addresses with a likely chip name and role |
| `3` / `n` | [NFC](./nfc) | Grove I2C | ST25R3916 (Unit NFC) | Read / write 13.56 MHz, NDEF / stored-card emulate, history |
| `4` / `g` | [GPS](./gps) | Grove UART or Cap UART | AT6668 (Unit / Cap LoRa GNSS) | Live / speed / sky / record; auto-detect source |
| `5` / `c` | [CC1101](../hardware/cc1101) | EXT14 SPI | CC1101 433 MHz 8-pin module | Probe, listen, short packets; wiring if missing |

## Shortcuts

| Key | Action |
|-----|--------|
| `1`–`8` | Open the child on the current page |
| `r` / `e` / `n` / `g` / `c` | Jump to RADIO / EXI2 / NFC / GPS / CC1101 |
| `[` `]` / arrows | Flip the shelf (when there are more than 8 items) |
| `ESC` / `GO` | Child → shelf → main menu |
| `h` | Help inside a child (the shelf has none) |

---

## Hardware

Cardputer-ADV exposes two common expansion ports. This shelf groups them, but **the protocols differ — do not mix 5 V onto a 3.3 V radio**.

### Left Grove (Ex_I2C)

HY2.0-4P rubber socket on the left with the screen facing you and the keyboard at the bottom. Firmware object: `M5Cardputer.Ex_I2C`. Related apps call `Ex_I2C.begin()` (boot only `setPort`s; without `begin` a Grove scan is empty).

| Order (top→bottom) | Pin | Role |
|--------------------|-----|------|
| 1 | GND | Ground |
| 2 | 5V | Power (for 5 V modules) |
| 3 | **G2** | **SDA** |
| 4 | **G1** | **SCL** |

Radio wiring: [Radio](../hardware/radio). For SPI devices on rear EXT14, see [CC1101](../hardware/cc1101) and [LS027](../hardware/ls027).

---

## I2C scan map (guesses only)

Scan range **8–119** (`0x08`–`0x77`). Green dot = known map, gray = unknown (`--` / `unknown`). The ExI2 table is a **likely Grove / Unit match**, not a driver list. External chips with real drivers are mainly the FM tuners, NFC, GPS, CC1101, and the main-menu [LS027](../hardware/ls027) app.

| Address | Likely chip | Role |
|---------|-------------|------|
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

Onboard confirmed (Hardware Test → InI2): `0x18` ES8311, `0x34` TCA8418, `0x68` BMI270.

---

## App APIs

Same enter / leave / update / handle convention as other apps; Help uses `close*` / `is*HelpVisible`.

### `app_ex_i2c` (shelf)

```cpp
void enterExI2cApp();
void leaveExI2cApp();
void updateExI2cApp();
void handleExI2cApp(const Keyboard_Class::KeysState& status);
bool handleExI2cBack();          // child → hub; false if already on hub
bool closeExI2cHelp();           // delegates Radio / scan / CC1101 / NFC / GPS Help
bool isExI2cHelpVisible();
bool isExI2cRadioActive();       // screenshot slug
bool isExI2cCc1101Active();
```

`main.cpp` calls `handleExI2cBack()` before leaving for the main menu. Leaving the shelf stops Radio, mutes any FM on the bus, and stands by CC1101 / NFC / GPS.

### `app_i2c_scan`

```cpp
void drawI2cScanApp(m5::I2C_Class& bus, const char* title, bool internal_bus);
void handleI2cScanApp(const String& key, m5::I2C_Class& bus,
                      const char* title, bool internal_bus);
bool closeI2cScanHelp(m5::I2C_Class& bus, const char* title, bool internal_bus);
bool isI2cScanHelpVisible();
void resetI2cScanHelp();
```

The Grove shelf passes `M5Cardputer.Ex_I2C, "ExI2", false`. Hardware Test InI2 / ExI2 share the same functions. `drawI2cScanApp` runs `bus.scanID(found)` then `silenceFmRadioOnBus(bus)`.

### `m5::I2C_Class`

Globals: `M5Cardputer.Ex_I2C`, `M5Cardputer.In_I2C`. Scan and drivers both sit on this layer:

| Method | Use |
|--------|-----|
| `begin()` | Init Grove / internal port |
| `isEnabled()` | Whether init ran |
| `scanID(bool result[120])` / `scanID(addr)` | Full scan or single-address probe |
| `getSDA()` / `getSCL()` | Current pins |
| `writeRegister*` / `readRegister*` | Register access |

See `api/M5Unified.md` (I2C_Class) in the repo for the lower-level list.

---

## Usage

1. Main menu `e` opens Grove. Warm-green cards: `1` RADIO, `2` EXI2, `3` NFC, `4` GPS, `5` CC1101.
2. **Radio**: plug a ready-made 4-pin board into the left Grove (G2=SDA, G1=SCL); headphones into the module jack. No chip → `NO MOD`. Keys: [Radio](../hardware/radio).
3. **Scan**: open EXI2 after plugging a device, or Hardware Test `8`. `r` rescans. Probing FM addresses may briefly unmute; the App mutes and standbys afterwards.
4. **NFC**: Unit NFC (ST25R3916) on the left Grove. See [NFC](./nfc).
5. **GPS**: Grove AT6668 Unit, or Adv + Cap LoRa-1262 GNSS; auto-detect on enter. See [GPS](./gps).
6. **CC1101**: buy a 433 MHz SPI 8-pin module; wire module pins 1–8 to the matching rear 14-pin numbers; VCC must be 3.3 V. If missing, start from the wiring page. See [CC1101](../hardware/cc1101).
7. Leaving a child or the whole shelf stops FM / NFC / GPS / CC1101 so ports are not left busy. LS027 is main menu `d`.
