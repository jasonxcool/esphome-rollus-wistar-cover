# ESPHome Wistar Cover

Control **Wistar** 433 MHz roller shutters natively from **Home Assistant via ESPHome** — using an ESP32 + a CC1101 transceiver. No MQTT broker, no Arduino library: the ESP acts as an additional Wistar remote, so your original handheld keeps working.

> Based on the protocol reverse-engineered by **bricodx** in
> [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT).
> This project ports that work into a native **ESPHome external component**
> (built-in `cc1101` + `remote_transmitter`, ESP-IDF framework), adding a
> `cover` entity with optional time-based position.

*Independent project, not affiliated with Wistar.*

---

## Which shutters?

Wistar roller shutter motors and their rebrands, 433.92/433.93 MHz with a
KeeLoq-style rolling code. Sold under several names:

- **Wistar** (WSRE / WSER series)
- **Rollus** (e.g. remote PILR-4, board `WSRE102-N`) — **tested**;
  distributed in Germany by [rolladenplanet.de](https://www.rolladenplanet.de)
- **FORTIA** (Castorama)
- **Alpha Motors** (WSRE/RE301), and other WSRE-family clones

Tested: **Rollus PILR-4 / WSRE102-N** on an **ESP32-C3** + CC1101.
bricodx's original tested a **WSRE1101N**. Other Wistar models very likely work;
feedback welcome.

## What it does / does not do

- ✅ Open / Stop / Close from Home Assistant (native ESPHome API, no MQTT)
- ✅ Pairs as an **extra** remote (your original remote still works)
- ✅ Optional **position estimate** (0–100 %) from measured travel times
- ✅ One ESP can drive many shutters (one `cover:` block each)
- ❌ **Transmit only** — the motor reports no real position; position is an
  estimate and may drift. Fully opening/closing re-syncs it.

## Hardware

| Part | Note |
|------|------|
| ESP32 (any, incl. **ESP32-C3**) | ESP-IDF framework |
| CC1101 **433 MHz** module | 3.3 V only, **not** 5 V |
| Antenna | **required** — coil or 17.3 cm wire |

### Wiring: ESP32 ↔ CC1101

The CC1101 connects to the ESP over **SPI** (4 wires) plus **GDO0** for the
transmit data, plus power. **3.3 V only — never 5 V.** No level shifter needed.

Example for an **ESP32-C3 Super Mini** (change the GPIOs in the YAML for other
boards; the names must match, the exact GPIO numbers are up to you):

| CC1101 pin | Signal | ESP32-C3 GPIO |
|------------|--------|---------------|
| VCC  | 3.3 V power | **3V3** (not 5V) |
| GND  | Ground | GND |
| SCK  | SPI clock | 4 |
| MISO (SO) | SPI data in | 5 |
| MOSI (SI) | SPI data out | 6 |
| CSN  | SPI chip select | 7 |
| GDO0 | TX data (OOK) | 3 |
| GDO2 | — | not connected |

On the common 8-pin CC1101 modules the header order is usually
`1 GND · 2 VCC · 3 GDO0 · 4 CSN · 5 SCK · 6 MOSI · 7 MISO · 8 GDO2`, but it
varies between makers — **check the silkscreen on your board** and wire by the
pin *names*, not by position.

**Antenna is mandatory:** use the coil antenna that ships with the module, or
solder a straight **17.3 cm** wire (433 MHz quarter-wave) to the antenna pad.
Without one the range is far too short to pair or control the motor.

## Install

1. Copy the `components/` folder next to your ESPHome YAML, so you have
   `<config>/esphome/components/wistar/…`.
2. Use the config below (see `example.yaml`). Framework must be **`esp-idf`**.
3. Compile & flash.
4. Add the device in Home Assistant (Settings → Devices & Services → ESPHome).

```yaml
esp32:
  board: esp32-c3-devkitm-1
  variant: esp32c3
  framework:
    type: esp-idf

external_components:
  - source:
      type: local
      path: components
    components: [wistar]

spi:
  clk_pin: 4
  mosi_pin: 6
  miso_pin: 5

cc1101:
  cs_pin: 7
  gdo0_pin:
    number: 3
    allow_other_uses: true
  frequency: 433.92MHz
  modulation_type: ASK/OOK
  output_power: 10

remote_transmitter:
  id: rf_tx
  pin:
    number: 3
    allow_other_uses: true
  carrier_duty_percent: 100%
  on_transmit:
    then: [cc1101.begin_tx]
  on_complete:
    then: [cc1101.set_idle]

wistar:

cover:
  - platform: wistar
    id: rollo1
    name: "Shutter 1"
    transmitter_id: rf_tx
    address: 0xA42CFF        # invent: 4 hex digits + FF
    open_duration: 25s       # optional, enables position
    close_duration: 25s

button:
  - platform: template
    name: "Shutter 1 pair"
    on_press:
      - wistar.pair: rollo1
```

## Pairing

The ESP joins as an additional remote (copy method), your original keeps working:

1. On the **original remote**: press **UP + DOWN together**.
2. Within 10 s: press **STOP 8×** → the shutter jogs (add-remote mode).
3. Within 10 s: press the **"… pair"** button in Home Assistant → the shutter
   jogs again = paired.

## Config options (`cover:` platform `wistar`)

| Option | Required | Description |
|--------|----------|-------------|
| `address` | yes | 24-bit, must end in `0xFF` (e.g. `0xA42CFF`). Unique per shutter, different from your real remote. |
| `transmitter_id` | yes | your `remote_transmitter` id |
| `open_duration` / `close_duration` | optional | both or neither; enables the 0–100 % position estimate |
| `initial_counter` | optional | default `0x80` |

## Notes

- `address` must end in `FF`. Other values pair but most commands get ignored.
- Position is time-based and `assumed_state`. Fully open/close to re-sync.
- Frequency: `433.92MHz`. If a motor is stubborn, try `433.922MHz`.
- The rolling-code counter is stored in flash (survives reboot/OTA).

## Credits & license

- Protocol, timings and rolling-code logic: **bricodx** —
  [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT)
- ESPHome component: this repository

MIT License — see [LICENSE](LICENSE).
