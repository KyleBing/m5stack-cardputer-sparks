# LS027B7DH01A Memory LCD

The Sharp **LS027B7DH01A** (often sold as “LCD TFT 2.7" 400×240”) is a **2.7" monochrome memory LCD**: reflective, no backlight, 1-bit pixel memory. It is not the on-board 1.14" ST7789 color panel, and it is not a generic SPI TFT.

Sparks firmware lights this panel from the [LS027 App](./ls027): main menu `d`. The built-in screen stays off and the whole UI runs on the glass. This page covers hardware: adapter-board bring-up, wiring to Cardputer-ADV, and the same nets on a custom PCB.

<figure class="wire-fig">
  <img src="https://github.com/user-attachments/assets/61c46608-8ef2-46c5-99ca-b694c113cbd2" width="1500" height="1000" alt="LS027 lit through an FPC adapter, showing the grid test pattern">
  <figcaption>The real setup: the bare LS027 panel’s FPC cable plugs into an adapter board, with Dupont jumpers running out. The panel is showing the grid test pattern.</figcaption>
</figure>

## Extra circuitry

On Cardputer-ADV, **5 V power and 3.3 V logic are enough**. No boost, buck, or dedicated driver IC is required.

| Item | Notes |
|------|--------|
| Supply | Panel **VDD / VDDA must be 4.8–5.5 V**. ADV EXT **#6 5VOUT** and Grove red are about 5 V and can feed the panel |
| Logic | SCLK / SI / SCS / DISP / EXTCOMIN VIH min is **2.7 V**; ESP32-S3 3.3 V can drive them directly |
| Level shift | Usually unnecessary. Datasheet VIL max is tight (~0.15 V); most 3.3 V MCUs still work. Add a shifter only if the image is unstable |
| Decoupling | Recommended, not a driver circuit: DISP–GND **0.1 µF**, VDDA–GND **≥0.1 µF**, VDD–GND **≥1 µF** |
| Adapter | Bare glass uses a **0.5 mm 10-pin FPC**. An FPC-to-2.54 mm board is mechanical, not circuitry |
| Boost | **Not needed** on Cardputer-ADV. Panel draw is tiny (~50–350 µW). Add a 5 V boost only if the host board has no 5 V rail |

Adafruit / Kuzyatech breakouts already include 5 V boost, an FPC socket, and level handling. A plain **FPC-to-2.54 mm adapter** is enough if you wire the bare panel as below.

The wiring below uses the **EXT 2.54-14P header built into Cardputer-ADV**. The earlier first-generation Cardputer (K132) lacks this header and only exposes Grove G1/G2.

## Bare panel pins

<figure class="wire-fig">
  <img src="/diagrams/ls027-fpc.svg" width="860" height="430" alt="LS027B7DH01A 10-pin FPC pinout">
  <figcaption>Bare-panel 10-pin FPC. Pin 1 is SCLK. If adapter silkscreen is mirrored, follow continuity, not left-to-right counting.</figcaption>
</figure>

### Counting pins with the glass face-up and the cable down

The datasheet numbers the FPC from the **rear**. Hold the panel like this: **display face up, flex cable pointing down, looking at the glass**. Left/right is then mirrored from the rear drawing:

```
Glass (display facing you)
        ┌─────────────────────┐
        │                     │
        └──────────┬──────────┘
                   │ cable down
     left  10  9  8  7  6  5  4  3  2  1  right
           VSSA VSS EXTMODE VDD VDDA DISP EXTCOMIN SCS SI SCLK
```

- **Leftmost pad is pin 10 (VSSA / analog GND)**
- **Rightmost pad is pin 1 (SCLK)**
- Left to right: `10 → 9 → 8 → 7 → 6 → 5 → 4 → 3 → 2 → 1`

Gold fingers sit on the back of the flex. Flip the whole panel so the rear faces you, cable still down: left is pin 1, right is pin 10. Folding only the cable toward you to see the gold swaps left/right again, so pick one pose and keep it.

After the FPC is in the adapter, trust the pin counted from the glass, then continuity-check to the adapter pad. Do not guess from adapter silkscreen left-to-right.

FPC pins 1–10:

| Pin | Name | Role |
|-----|------|------|
| 1 | SCLK | SPI clock |
| 2 | SI | SPI data (write-only, no MISO) |
| 3 | SCS | Chip select, **active HIGH** (opposite of typical SPI) |
| 4 | EXTCOMIN | External COM inversion |
| 5 | DISP | High = show memory; low = all white, memory kept |
| 6 | VDDA | Analog 5 V |
| 7 | VDD | Digital 5 V |
| 8 | EXTMODE | COM inversion mode |
| 9 | VSS | Logic GND |
| 10 | VSSA | Analog GND |

`EXTMODE`:

- **L**: tie to GND. COM inversion rides in the serial VCOM bit. Fewest wires; fine for prototypes.
- **H**: tie to VDD (5 V). COM inversion comes from `EXTCOMIN` pulses. Better on a custom PCB, or if the image sits unchanged for a long time.

COM must invert periodically or the liquid crystal degrades.

## Check the adapter first

<figure class="wire-fig">
  <img src="/diagrams/ls027-adapter.svg" width="860" height="250" alt="Bare panel through an FPC adapter to Cardputer-ADV">
  <figcaption>Prototype stack: panel → 0.5 mm FPC adapter → jumpers → rear EXT14. Cheap adapters usually have no boost.</figcaption>
</figure>

Most **10-pin / 0.5 mm FPC to 2.54 mm** boards only fan out the FPC. No boost, no level shift. Before inserting the panel:

1. **Pitch must be 0.5 mm, 10 pins.** 0.3 mm / 1.0 mm sockets will not fit.
2. **Contact side must match the FPC gold fingers.** Fingers down → bottom-contact; fingers up → top-contact. The wrong side shows nothing. Dual-contact sockets are the least fussy.
3. **Power off before plugging the FPC.** Continuity-check the direction. If adapter `1` reaches the panel `SCLK` side and `10` reaches `VSSA`, use the forward wiring. If `10` reaches `SCLK` and `1` reaches `VSSA`, the adapter is reversed; use the [reversed wiring](#reversed-wiring) below.

## Adapter wiring to Cardputer-ADV

<div class="photo-row">
  <figure class="wire-fig">
    <img src="https://github.com/user-attachments/assets/0a40b859-3770-455b-991f-35ae403757ec" width="1500" height="1000" loading="lazy" alt="Cardputer-ADV running the LS027 App with jumpers in its top 14P header">
    <figcaption>Front: jumpers plugged into the 14P header on the top edge, the built-in screen shows the status page from an earlier version.</figcaption>
  </figure>
  <figure class="wire-fig">
    <img src="https://github.com/user-attachments/assets/d6f945b6-842a-4f50-92b6-3528ad1b2f84" width="1500" height="1000" loading="lazy" alt="Close-up of jumpers plugged into the Cardputer-ADV 14P header">
    <figcaption>Close-up of the 14P header. Follow the wiring diagrams below for exact pin positions.</figcaption>
  </figure>
</div>

For prototypes use the fewest-wire **EXTMODE = GND** hookup. Take power from rear **#6 5VOUT** and ground from **#4 GND**. **#2 5VIN** is the Cardputer power input — do not take panel power from it.

First find which adapter pin reaches **SCLK**: `1` means [forward wiring](#forward-wiring), `10` means [reversed wiring](#reversed-wiring). Each signal uses the same 14P hole in both; only the adapter numbers flip.

How to read the 14P view: look straight into the 14P socket on the top edge of the Cardputer-ADV. The diagram defaults to **front (screen) up**; use the switch above it for **back (dark cover) up**. Switching only rotates the 14P view by 180°, and the connections stay the same. Pin numbers follow the official Cap-Bus.

### Forward wiring {#forward-wiring}

Use this when adapter pin `1` reaches SCLK.

<figure class="wire-fig">
  <Ext14Wiring name="ls027-wire-fwd" height="800" alt="LS027 forward wiring: 14P view and adapter pins 1–10" />
  <figcaption>Forward wiring: adapter 1 = SCLK. The number in the middle of each 14P cell is the adapter pin to connect.</figcaption>
</figure>

| No. | Adapter | Rear 14-pin | Cardputer | Notes |
|---|---------|-------------|-----------|--------|
| **1** | `SCLK` | **#7** | **G40** | SPI clock, shared with microSD |
| **2** | `SI` | **#9** | **G14** | SPI data, shared with microSD |
| **3** | `SCS` | **#13** | **G5** | Chip select; do not use SD CS G12. If a Cap is attached, G5 may already be taken — move SCS to a free GPIO |
| **4** | `EXTCOMIN` | **#4** | GND | May sit at GND when EXTMODE=L |
| **5** | `DISP` | — | 3.3 V or **#5 G6** | Always-on may also tie to 5 V; EXT14 has **no** 3.3 V pin |
| **6** | `VDDA` | **#6** | 5VOUT | Analog 5 V |
| **7** | `VDD` | **#6** | 5VOUT | Digital 5 V |
| **8** | `EXTMODE` | **#4** | GND | Serial COM |
| **9** | `VSS` | **#4** | GND | Logic GND |
| **10** | `VSSA` | **#4** | GND | Analog GND |

```
LS027B7DH01A          Cardputer-ADV EXT14
─────────────────────────────────────────
1  SCLK     ───────   #7   G40
2  SI       ───────   #9   G14
3  SCS      ───────   #13  G5
4  EXTCOMIN ───────   GND
5  DISP     ───────   3.3 V or G6 (#5); always-on may also use 5 V
6  VDDA     ───────   #6   5VOUT
7  VDD      ───────   #6   5VOUT
8  EXTMODE  ───────   GND
9  VSS      ───────   #4   GND
10 VSSA     ───────   #4   GND
```

### Reversed wiring (mirrored adapter numbers) {#reversed-wiring}

If adapter `1` reaches **SCLK**, use the forward wiring above; if adapter `10` reaches **SCLK**, use the reversed wiring below. The mapping is **adapter number = 11 − panel pin**. The Cardputer side stays the same.

With the display face up and the cable running straight down into the adapter, from left to right:

| Adapter | Leftmost (VSSA) | Between | Rightmost (SCLK) |
|---|---|---|---|
| Forward (same as panel pins) | 10 | 9 → 2 | **1** |
| Reversed | 1 | 2 → 9 | **10** |

A folded or flipped cable swaps left and right, so trust the traces or a continuity check. The table below applies only to 10-pin 1:1 adapters.

<figure class="wire-fig">
  <Ext14Wiring name="ls027-wire-rev" height="800" alt="LS027 reversed wiring: 14P view and adapter pins 1–10" />
  <figcaption>Reversed wiring: adapter 10 = SCLK. The number in the middle of each 14P cell is the adapter pin to connect.</figcaption>
</figure>

| Adapter number (reversed) | Signal | Rear 14-pin | Cardputer | Panel pin |
|---|---|---|---|---|
| **1** | `VSSA` | **#4** | GND | 10 |
| **2** | `VSS` | **#4** | GND | 9 |
| **3** | `EXTMODE` | **#4** | GND | 8 |
| **4** | `VDD` | **#6** | 5VOUT | 7 |
| **5** | `VDDA` | **#6** | 5VOUT | 6 |
| **6** | `DISP` | — | 3.3 V or **#5 G6** | 5 |
| **7** | `EXTCOMIN` | **#4** | GND | 4 |
| **8** | `SCS` | **#13** | **G5** | 3 |
| **9** | `SI` | **#9** | **G14** | 2 |
| **10** | `SCLK` | **#7** | **G40** | 1 |

```
Adapter (rev)         Cardputer-ADV EXT14
─────────────────────────────────────────
1  VSSA     ───────   #4   GND
2  VSS      ───────   #4   GND
3  EXTMODE  ───────   GND
4  VDD      ───────   #6   5VOUT
5  VDDA     ───────   #6   5VOUT
6  DISP     ───────   3.3 V or G6 (#5); always-on may also use 5 V
7  EXTCOMIN ───────   GND
8  SCS      ───────   #13  G5
9  SI       ───────   #9   G14
10 SCLK     ───────   #7   G40
```

**Confirm direction before power-up.** Using the wrong order puts 5 V on the wrong signal pins, which may damage the panel or board. With power off, trace the cable or continuity-check to find which adapter number reaches the SCLK end.

### Notes for both orders

- **Do not put 5 V on SCLK / SI / SCS.** Those pins are 3.3 V logic.
- `DISP` may legally sit at VDD (5 V); 3.3 V is safer, or use G6 to blank the panel.
- `MISO` / G39 is unused.
- Keep jumpers short. Caps are optional on a first prototype; if the image flickers or contrast wanders, add the VDD / VDDA capacitors on the adapter.
- SPI shares G40 / G14 with microSD; chip-select must stay separate. Current CC1101 firmware uses **G13**; G5 is only optional GDO2. This panel can use **G5** as `SCS` on a bare header. Cap modules usually take EXT **G5** as chip-select — pick another free GPIO if a Cap is plugged in.

A more robust COM setup is **EXTMODE=H**: `EXTMODE` to VDD (5 V), `EXTCOMIN` to a spare GPIO such as **#3 G4**, pulsed at about 1 Hz in firmware. On a reversed adapter, `EXTMODE` is `3` and `EXTCOMIN` is `7`.

## What a custom PCB needs

If the host board already has a **stable 4.8–5.5 V rail** (USB 5 V or a boosted 5 V), this panel needs **no** driver IC, level shifter, or dedicated supply. Put the connector, decoupling, and a few straps on the board.

<figure class="wire-fig">
  <img src="/diagrams/ls027-pcb.svg" width="860" height="430" alt="LS027 custom PCB nets">
  <figcaption>Recommended custom-PCB nets. If the host already has 5 V, no boost or driver IC is required. Signals stay 3.3 V except the EXTMODE strap.</figcaption>
</figure>

Suggested schematic:

```
MCU 3.3 V SPI                 LS027B7DH01A
SCLK  --------------------->  1 SCLK
MOSI  --------------------->  2 SI
GPIO  --------------------->  3 SCS      10 kΩ pull-down to GND
GPIO / 1 Hz PWM ----------->  4 EXTCOMIN
GPIO  --------------------->  5 DISP     10 kΩ pull-down, C1 0.1 µF to GND
5 V   --------------------->  6 VDDA     C2 ≥0.1 µF to GND
5 V   --------------------->  7 VDD      C3 ≥1 µF to GND
5 V   --------------------->  8 EXTMODE  strap high on a product board
GND   --------------------->  9 VSS
GND   ---------------------> 10 VSSA
```

| Cap | Location | Recommended |
|-----|----------|-------------|
| C1 | DISP–VSS | 0.1 µF ceramic |
| C2 | VDDA–VSS | ≥0.1 µF ceramic |
| C3 | VDD–VSS | ≥1 µF ceramic |

Notes:

- Add a **5 V boost only if the board has no 5 V**, just 3.3 V / a Li-ion cell. Average panel power is tens to hundreds of µW; a small charge pump is enough. Keep the boost output inside 4.8–5.5 V.
- Signals stay 3.3 V. **Do not put 5 V on SCLK / SI / SCS / DISP / EXTCOMIN.** Tying `EXTMODE` high to VDD (5 V) is correct.
- On a custom PCB prefer **EXTMODE = 5 V**, with MCU `EXTCOMIN` pulses at about **1 Hz**, so COM still inverts when the image is not refreshed.
- Pull `SCS` and `DISP` down so they do not float during MCU reset. `SCS` idle is low.
- Bring `VDD` and `VDDA` up together, or `VDD` first. Place the capacitors next to the connector.
- Power-on order: 5 V first → clear the panel → then raise `DISP`.

## Connector and mechanics

Datasheet 10-pin / 0.5 mm sockets:

| Part | Contacts |
|------|----------|
| Hirose **FH34SRJ-10S-0.5SH** | Top and bottom |
| Panasonic **AYF531035** | Top and bottom |
| SMK **CFP-4510-0150F** | Top |
| SMK **CFP-4610-0150F** | Bottom |

Pick top/bottom contact from the **panel gold-finger orientation**, or use a dual-contact socket. Bend the FPC **0.8–6 mm** from the glass edge, inner radius ≥ **R0.45**. Do not fold toward the front polarizer, and keep the housing off the metal edge of the FPC. Shield the gate-driver area around the glass from light, and do not clamp the glass with screws or the case.

## Driver notes

The LS027 App follows these driver notes:

1. Use **SPI Mode 0, LSB first, clock ≤ 2 MHz**.
2. Treat **SCS as idle-low, transfer-high**. Hardware SPI CS is usually active-low; toggle the CS GPIO in software.
3. Keep a **400×240 / 8 = 12 KB** framebuffer. The panel is write-only. ESP32-S3 has enough RAM.
4. Remember there is no backlight; the panel is read by reflected light. Dark rooms need external illumination.
5. If microSD or CC1101 is also on the bus, keep chip-selects separate.

Usage: [LS027 App](./ls027). See also: [Cardputer-ADV pinout](https://docs.m5stack.com/en/core/Cardputer-Adv). CC1101 SPI use of EXT14: [CC1101](/en/hardware/cc1101).
