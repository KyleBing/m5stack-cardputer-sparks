# Radio

Open from: main menu `e` → [Grove](../apps/ex-i2c) `1` / `r`

FM radio on the left Grove port. Buy a ready-made **TEA5767** or **RDA5807M** 4-pin module (I2C `0x60` or `0x10`/`0x11`); both share one UI. Audio comes from the **module headphone jack**. Chip notes and driver APIs are at the end of this page.

On enter it probes left Grove (Ex_I2C). No chip → `NO MOD`. Saved stations start on the first entry; otherwise the dial sits mid-band. If the system clock is set, the left side shows the station index above `HH:MM`. The last Help page is a Cardputer-ADV left Grove pin diagram.

## Screenshots

**Playing / no module / station list**

<div class="shot-row">

![radio-playing](/shots/app_radio_playing.png)
![radio-no-module](/shots/app_radio_no_module.png)
![radio-stations](/shots/app_radio_station_list.png)

</div>

## Module & wiring

Buy a **ready-made 4-pin board**. Neither TEA5767 nor RDA5807M needs soldering. Search for `TEA5767` or `RDA5807M` and pick a module that already brings out **SDA / SCL / VCC / GND** and has a 3.5 mm headphone jack. Plug it in with Dupont or a Grove jumper.

Do not buy a bare board that still needs headers, an antenna, or an audio jack soldered on.

<figure class="wire-fig">
  <img src="https://github.com/user-attachments/assets/5c786f9f-5b91-4530-8fc8-e2a668969ba1" width="1500" height="1000" loading="lazy" alt="Cardputer-ADV playing 89.8 MHz through a radio module">
  <figcaption>The real setup: the radio module at lower left connects to the left Grove port. This photo adds an amplifier board and a small speaker; wired 3.5 mm headphones or powered speakers plugged into the module jack work too.</figcaption>
</figure>

The front view below shows the Cardputer-ADV left Grove port **with the screen up, looking straight into the socket**. Left to right: GND, 5V, G2, G1. Slide the switch next to it to **5VOUT** so the port powers the module.

<figure class="wire-fig">
  <img src="/diagrams/radio-wire-en.svg" width="800" height="650" alt="Radio wiring: Grove front view and module 4 pins">
  <figcaption>Colors follow a standard Grove cable. Match the module's silkscreen names; the order shown is only an example.</figcaption>
</figure>

### Which connector

Use the **left-side Grove** (HY2.0-4P), not the rear EXT header. With the screen facing you and the keyboard at the bottom, that 4-pin rubber socket is **Ex_I2C**. Top → bottom:

| Order (top→bottom) | Pin | Role |
|--------------------|-----|------|
| 1 | GND | Ground |
| 2 | 5V | Power |
| 3 | **G2** | **SDA** |
| 4 | **G1** | **SCL** |

### Four pins

Pin order on the module varies by seller. Match **silkscreen names** to the left Grove; do not count left-to-right:

| Module 4-pin | Left Grove |
|--------------|------------|
| **SDA** | **G2** |
| **SCL** | **G1** |
| **VCC** / VDD | **5V** |
| **GND** | **GND** |

Headphones go in the module’s 3.5 mm jack — not the Cardputer speaker, and **not AirPods / Bluetooth**. Many modules use the headphone cable as the antenna; use a wired 3.5 mm headset or speaker. [ExI2C](../apps/i2c) should then show TEA5767 at `0x60`, or RDA5807M at `0x10` / `0x11`.

> TEA5767 has no chip volume — use the headphone volume. RDA5807M: main-screen `-=` (5×3 yellow grid beside signal) or Tuner → Volume.

## Shortcuts

Full list: `h` Help (multi-page).

| Key | Action |
|-----|--------|
| `h` | Help |
| `←` `→` | Seek previous / next station; press same again to stop |
| `↑` `↓` | Fine tune step |
| `-` `=` | RDA: volume · TEA: step tune |
| `[` `]` | Previous / next saved station |
| `a` | Auto scan and save |
| `m` / `o` | Mute / force mono |
| `s` / **BtnA** | Blank screen; any key or BtnA wakes |
| `l` | Station list |
| `t` | Open / close Tuner |
| `i` | RDS info (RDA only) |
| `1`–`0` | Jump to station slot |

On the main screen, **30s** idle auto-blanks (audio keeps playing). Help / list / Tuner / seek do not auto-blank.

In the list: arrows select, `Enter` tunes and exits, `r` rename, `n` add current freq, `d` / Backspace delete, `c` clear all and save, `p` pin to top.

## Tuner

From the main radio screen press **`t`** to open Tuner (settings list); press `t` or `ESC` again to return. Changes apply to the chip immediately and are saved.

| Key | Action |
|-----|--------|
| ↑ ↓ / `;` `.` etc. | Move between items |
| Tab / Shift+Tab | Next / previous item |
| `Enter` / `Space` / `=` | Next value |
| `-` | Previous value |
| `t` | Close Tuner |
| `h` | Tuner Help |

### TEA5767 items

| Item | Values | Meaning |
|------|--------|---------|
| Band | Europe / Japan | Europe 87.5–108 MHz; Japan 76–91 MHz |
| De-emphasis | 50 us / 75 us | De-emphasis: EU/JP 50µs, North America 75µs |
| Seek mode | Software / Hardware | Software = step seek; Hardware = chip seek |
| Seek stop | Low / Mid / High | Hardware seek stop threshold (higher = pickier) |
| Injection | High / Low | Local-oscillator injection side; flip if a station is noisy |
| Soft mute | On / Off | Soft mute on weak stations |
| High cut | On / Off | High-cut on weak stations |
| Noise cancel | On / Off | Stereo noise cancelling |
| Channel mute | Off / Left / Right | Mute left or right channel |

### RDA5807M items

Extra bands, step, volume, and station data vs TEA:

| Item | Values | Meaning |
|------|--------|---------|
| Band | 87-108 / 76-91 / 76-108 / 65-76 / 50-76 | Europe / Japan / wide / East Europe / low FM |
| Step | 100 kHz / 200 kHz / 50 kHz / 25 kHz | Tune step |
| De-emphasis | 50 us / 75 us | Same as TEA |
| Seek mode | Software / Hardware | Same as TEA |
| Seek threshold | 0–15 | Hardware seek SNR threshold (default 2; higher = stricter; valid-station checked after stop) |
| Seek wrap | On / Off | Wrap at band edges while seeking |
| Volume | 0–15 | Chip volume |
| Bass boost | On / Off | Bass boost |
| Soft mute | On / Off | Soft mute on weak stations |
| Soft blend | On / Off | Blend weak stereo toward mono |
| Radio data | On / Off | European RDS |
| US radio data | On / Off | North-American RBDS |
| Auto freq | On / Off | Auto frequency control; leave On |

Main screen `i` shows station data (name / radio text, …); RDA only.

## Usage

1. Plug the ready-made 4-pin module into the **left Grove** (G2=SDA, G1=SCL); headphones into the module jack.  
2. Press `e` on the main menu, then `r`. Header shows the chip name; dial green = saved station, cyan = active.  
3. Seek with arrows, or `a` for auto scan; `l` to manage stations.  
4. Press `t` for Tuner (band / seek mode — tables above).  
5. Leaving the App puts the chip in standby.

## Chips

### TEA5767 (FM)

| Item | Value |
|------|-------|
| Bus | I2C address **`0x60`** |
| Port | Grove G2/G1 first, then In_I2C G8/G9 |
| Frequency unit | 0.01 MHz (`9850` = 98.50 MHz) |
| Bands | Europe 87.50–108.00 MHz; Japan 76.00–91.00 MHz |
| Step | 0.10 MHz |
| Volume | No chip volume — use the headphone knob |
| Probe | `scanID(0x60)`; writes a 5-byte register block |
| Source | `include/tea5767.h`, `src/tea5767.cpp` |

Features: tune, mute, force mono, soft mute, high-cut (HCC), stereo noise cancel (SNC), 50/75 µs de-emphasis, high/low-side injection (HLSI), hardware seek (SM/SUD/SSL), L/R channel mute, standby. Level ADC updates only after a register write; the UI periodically calls `kickAdc()`.

### RDA5807M (FM + RDS)

| Item | Value |
|------|-------|
| Bus | I2C sequential **`0x10`**, random **`0x11`** |
| Port | Same as TEA5767 |
| Frequency unit | 0.01 MHz |
| Bands | 87–108 / 76–91 / 76–108 / 65–76 / 50–76 MHz |
| Spacing | 25 / 50 / 100 / 200 kHz |
| Volume | Chip 0–15 |
| Probe | Read register `0x00`; chip-ID high byte is `0x58` |
| Source | `include/rda5807m.h`, `src/rda5807m.cpp` |

Features: tune / hardware seek, mute, output high-Z, bass boost, soft mute, soft blend, AFC, RDS/RBDS (PS, RT, CT, AF), optional I2S. An I2C scan write-probe can wake the RF; afterwards `silence()` writes `0x02 = 0` (ENABLE off, audio high-Z).

`FmTuner::begin()` **probes RDA first, then TEA**. If both sit on the bus, RDA wins.

Fallback: if Grove has no FM chip, Radio retries `M5Cardputer.In_I2C` (EXT **G8=SDA / G9=SCL**).

## APIs

### `app_radio`

```cpp
void enterRadioApp();
void leaveRadioApp();
void silenceFmRadioOnBus(m5::I2C_Class& bus); // mute + standby after a scan probe
void updateRadioApp();
void handleRadioApp(const Keyboard_Class::KeysState& status);
bool closeRadioHelp();
bool closeRadioStations();
bool closeRadioSeek();
bool isRadioHelpVisible();
```

## Driver APIs

The Radio App talks to both FM chips through `FmTuner`; chip-specific extras still come from `tea()` / `rda()`. Frequencies are always **0.01 MHz**.

### `FmTuner` (`include/fm_tuner.h`)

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
bool readStatus(Status& out);            // RSSI scaled to 0–15
void refreshSignal();                    // TEA: kickAdc

void setMute(bool on);
void setMono(bool on);
void setStandby(bool on);
void startSearch(bool up);
void abortSearch();

Tea5767& tea();
Rda5807m& rda();
```

`Status`: `freq_centi`, `rssi` (0–15), `raw_rssi`, `quality`, `stereo`, `ready`, `band_limit`, `valid_station`, `rds_ready` / `rds_synced`.

TEA-only setters (no register writes in RDA mode): `setJapanBand`, `setDeemphasis75`, `setHighSideInjection`, `setSoftMute`, `setHighCut`, `setStereoNoiseCancel`, `setSeekStop`, `setChannelMute`.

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

Diagnostics: `readRegister` / `writeRegister` only for public registers; writes limited to `0x02`–`0x08`.
