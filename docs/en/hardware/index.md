# Third-party Hardware

Buying, wiring, and using the third-party add-on modules the firmware supports. M5Stack's own [NFC](../apps/nfc) and [GPS](../apps/gps) units stay under [Grove](../apps/ex-i2c).

| Hardware | Interface & power | Open with | Use |
|---|---|---|---|
| [Radio](./radio) (TEA5767 / RDA5807M) | Left Grove, I2C, Grove 5V | `e`&nbsp;→&nbsp;`r` | FM radio, auto scan; RDA5807M adds RDS |
| [CC1101](./cc1101) | Rear EXT14, SPI, **3.3 V** via an external buck | `e`&nbsp;→&nbsp;`c` | 433 MHz short packets |
| [LS027 memory LCD](./ls027) | Rear EXT14, SPI, 5 V (#6 5VOUT) | `d` | 2.7" 400×240 mono panel for a clock, stopwatch, and countdown |

For LS027 adapters, [reversed wiring](./ls027-memory-lcd#reversed-wiring), and a custom PCB, see the [LS027 hardware notes](./ls027-memory-lcd).

<div class="photo-row">
  <figure class="wire-fig">
    <img src="https://github.com/user-attachments/assets/0a40b859-3770-455b-991f-35ae403757ec" width="1500" height="1000" alt="Cardputer-ADV running the LS027 App with jumpers in its top 14P header">
    <figcaption>LS027 attached: jumpers plugged into the EXT14 header on the top edge.</figcaption>
  </figure>
  <figure class="wire-fig">
    <img src="https://github.com/user-attachments/assets/d6f945b6-842a-4f50-92b6-3528ad1b2f84" width="1500" height="1000" alt="Close-up of jumpers plugged into the Cardputer-ADV 14P header">
    <figcaption>Close-up of the EXT14 header. See each module’s wiring diagram for exact pin positions.</figcaption>
  </figure>
</div>

## Before wiring

- Power off before connecting or disconnecting anything.
- EXT14 is the 14-pin header on the top edge of Cardputer-ADV.
- EXT14 and the left Grove only supply 5 V. **CC1101 needs 3.3 V through a buck converter** and must not be wired straight to 5 V.
- Take power from EXT14 **#6 5VOUT**, not **#2 5VIN**.
- CC1101 and LS027 share G40 / G14 / G5, so connect only one at a time.
