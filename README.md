# ESPHome Wistar Cover

Control **Wistar** 433 MHz roller shutters natively from **Home Assistant via ESPHome** — using an ESP32 + a CC1101 transceiver. No MQTT broker, no Arduino library: the ESP acts as an additional Wistar remote, so your original handheld keeps working — and the ESP **listens to that handheld too**, so pressing the physical remote updates the state in Home Assistant in real time.

> Based on the protocol reverse-engineered by **bricodx** in
> [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT).
> This project ports that work into a native **ESPHome external component**
> (built-in `cc1101` + `remote_transmitter` + `remote_receiver`, ESP-IDF
> framework), adding a `cover` entity with optional time-based position and
> **bidirectional sync** with the physical remote — all on a **single GDO0 pin**.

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
- ✅ **Listens to the physical remote** — pressing it updates the HA state /
  position live (set `remote_address`), **on the same single GDO0 pin**
- ✅ Several remotes per shutter (`remote_address` accepts a list)
- ✅ Recognizes a **long STOP press** on the remote and follows the move to the
  position stored in the motor (`favorite_position`)
- ✅ **Moves to the stored position from Home Assistant** (`wistar.favorite`)
- ✅ Reports **remote button presses as events**, short and long, for automations
- ✅ **Measures the travel times** itself (`wistar.calibrate`)
- ✅ **Learns remotes with a button**, without copying addresses
  (`wistar.learn_remote`)
- ✅ Optional **position estimate** (0–100 %) from measured travel times
- ✅ One ESP can drive many shutters (one `cover:` block each)
- ✅ Built-in **sniffer**: press an unknown remote and the log prints the exact
  `remote_address` line to copy
- ⚠️ The motor itself reports no position; the 0–100 % value is a **time-based
  estimate** (`assumed_state`) and may drift — fully opening/closing re-syncs it.

## Hardware

| Part | Note |
|------|------|
| ESP32 (any, incl. **ESP32-C3**) | ESP-IDF framework |
| CC1101 **433 MHz** module | 3.3 V only, **not** 5 V |
| Antenna | **required** — coil or 17.3 cm wire |

### Wiring: ESP32 ↔ CC1101

The CC1101 connects to the ESP over **SPI** (4 wires) plus **GDO0** for the
RF data, plus power. **3.3 V only — never 5 V.** No level shifter needed.
**GDO0 carries both transmit and receive** — `cc1101.begin_tx` / `begin_rx`
flip the pin direction, so receiving the physical remote needs **no extra wire**
(GDO2 stays unconnected).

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
| GDO0 | TX **and** RX data (OOK) | 3 |
| GDO2 | — | not connected |

On the common 8-pin CC1101 modules the header order is usually
`1 GND · 2 VCC · 3 GDO0 · 4 CSN · 5 SCK · 6 MOSI · 7 MISO · 8 GDO2`, but it
varies between makers — **check the silkscreen on your board** and wire by the
pin *names*, not by position.

**Antenna is mandatory:** use the coil antenna that ships with the module, or
solder a straight **17.3 cm** wire (433 MHz quarter-wave) to the antenna pad.
Without one the range is far too short to pair or control the motor.

## Install

1. Use the config below (see `example.yaml`). Framework must be **`esp-idf`**.
2. ESPHome downloads the component from GitHub, there is nothing to copy
   ([updates](#updates)).
3. Compile & flash.
4. Add the device in Home Assistant (Settings → Devices & Services → ESPHome).

```yaml
esp32:
  board: esp32-c3-devkitm-1
  variant: esp32c3
  framework:
    type: esp-idf

external_components:
  - source: github://jasonxcool/esphome-rollus-wistar-cover@main
    components: [wistar]
    refresh: 1h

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
    then: [cc1101.begin_rx]   # return to receive after sending

# Receiver: hears the physical remote on the SAME GDO0 pin (no extra wire)
remote_receiver:
  id: rf_rx
  pin:
    number: 3
    allow_other_uses: true
  filter: 100us
  idle: 4ms
  tolerance: 25%
  on_raw:
    then:
      - lambda: "esphome::wistar::wistar_feed_rx(x);"

wistar:

cover:
  - platform: wistar
    id: rollo1
    name: "Shutter 1"
    transmitter_id: rf_tx
    address: 0xXXXXFF            # replace XXXX: 4 hex digits you invent + FF
    # remote_address: 0xYYYYYY   # optional: your physical remote (from the log)
    open_duration: 25s         # optional, enables position
    close_duration: 25s

button:
  - platform: template
    name: "Shutter 1 pair"
    on_press:
      - wistar.pair: rollo1
```

### Updates

With `source: github://…@main`, ESPHome fetches the component itself. To update,
install the device again in ESPHome; `refresh: 1h` means it looks for a new
version at most once an hour. Nothing changes on the device until you install.

To stay on one version, replace `main` with a commit ID. To use local files
instead, copy the `components/` folder next to your YAML and use:

```yaml
external_components:
  - source:
      type: local
      path: components
    components: [wistar]
```

### Replace the address placeholders

The addresses in this README and in `example.yaml` are placeholders. ESPHome
reports an error until you replace the letters with hex digits (`0`–`9`,
`A`–`F`):

| Placeholder | Replace with |
|-------------|--------------|
| `0xXXXXFF` (`address`) | Invent 4 hex digits for `XXXX` and keep the `FF`. Pick a different value for every shutter, and do not change it after pairing, or you have to pair again. |
| `0xYYYYYY`, `0xZZZZZZ` (`remote_address`) | The 6 digits of your own remote. Leave the option out for the first flash, press a button on the remote and copy the value after `rxaddr` from the log ([details](#receiving-the-physical-remote-state-sync)). Or leave it out for good and [learn the remote with a button](#learning-remotes-with-a-button). |

Also put `cc1101.begin_rx` in `esphome: → on_boot:` (priority `-100`) so the
radio starts listening after boot — see `example.yaml`.

## Pairing

The ESP joins as an additional remote (copy method), your original keeps working:

1. On the **original remote**: press **UP + DOWN together**.
2. Within 10 s: press **STOP 8×** → the shutter jogs (add-remote mode).
3. Within 10 s: press the **"… pair"** button in Home Assistant → the shutter
   jogs again = paired.

## Receiving the physical remote (state sync)

The ESP also **listens** on GDO0. When you press your physical handheld, the ESP
decodes the telegram, checks its CRC-8, and — if the remote's identity matches a
`remote_address` you configured — mirrors the move into Home Assistant (open /
stop / close + position), **without transmitting anything itself**.

Note that your physical remote has its **own** identity, different from the
`address` the ESP transmits under — the motor simply knows both as separate
remotes. So no counter conflict: the two run independently.

**Finding your remote's `remote_address`:**

1. Flash with the `remote_receiver` wired up (see above) and open the ESPHome log.
2. Press any button on the physical remote. The built-in sniffer prints:
   ```
   [wistar.rx] Frame .. .. .. | CRC=OK cmd=0x80 ... rxaddr=0xYYYYYY
   [wistar.rx] Unknown remote -> rxaddr: 0xYYYYYY | key: UP
   [wistar.rx] >>> add 'remote_address: 0xYYYYYY' to the matching cover.
   ```
3. Copy that `rxaddr` value (6 hex digits in place of `YYYYYY`) into the shutter's
   `remote_address:` and re-flash.

Now pressing the handheld updates Home Assistant live. Each shutter can listen
for its own remote; the 4-channel remotes send a different identity per channel.

**Several remotes for one shutter:** give a list, and a press on any of them is
mirrored:

```yaml
    remote_address: [0xYYYYYY, 0xZZZZZZ]
```

### Learning remotes with a button

Instead of copying the address from the log, let the ESP learn it:

```yaml
cover:
  - platform: wistar
    # ...
    remote_status:
      name: "Shutter 1 remotes"

button:
  - platform: template
    name: "Shutter 1 learn remote"
    on_press:
      - wistar.learn_remote: rollo1
  - platform: template
    name: "Shutter 1 forget remotes"
    on_press:
      - wistar.forget_remotes: rollo1
```

1. Press "learn remote" in Home Assistant.
2. Within 30 seconds, press a key on the remote (STOP is a good choice, the
   shutter does not start moving). On a multi-channel remote, select the
   shutter's channel first.
3. `remote_status` shows the address that was learned (texts are in German).

- Each shutter learns its own remotes, up to 8 in addition to `remote_address`.
  They are stored in flash.
- The ESP takes the first remote it hears. If that was a neighbor's, use
  `wistar.forget_remotes` and try again. It removes all learned remotes of this
  shutter, those in `remote_address` stay.
- Learning only affects what Home Assistant sees. It does not pair anything with
  the motor.
- The [events](#remote-buttons-as-events) still need the address in the YAML; you
  can copy it from `remote_status`.

## Long STOP press (stored position)

Holding STOP on the remote sends the motor to a position stored in the motor
itself. The remote simply repeats the normal STOP telegram while the button is
held (about every 58 ms), and the motor does not report where it goes. Tell the
component where that position is, and Home Assistant follows the move:

```yaml
    open_duration: 25s
    close_duration: 25s
    favorite_position: 23%
```

- STOP held for `favorite_hold_time` (default `400ms`) or longer counts as long;
  the estimate then runs to `favorite_position`. The ESP transmits nothing.
- A short STOP still just stops, also during that move.
- To find the value, fully open the shutter, hold STOP, and estimate how far
  open it is when it comes to rest (0 % = closed, 100 % = open).
- Without `favorite_position`, a long STOP is treated like a short one.
- If Home Assistant starts moving on a slightly longer tap but the shutter does
  not, raise `favorite_hold_time`.

### Setting the percentage in Home Assistant

With `favorite_number`, each shutter gets its own slider for this value, so you
can correct it without installing again:

```yaml
    favorite_position: 23%     # starting value
    favorite_number:
      name: "Shutter 1 favorite position"
```

The slider only changes what Home Assistant displays, not where the motor goes.
The value is stored in flash and applies until you change `favorite_position` in
the YAML.

### Moving there from Home Assistant

The `wistar.favorite` action sends a long STOP, just like the remote, so the
motor moves to its stored position:

```yaml
button:
  - platform: template
    name: "Shutter 1 favorite"
    on_press:
      - wistar.favorite: rollo1
```

With `favorite_position` set, the position estimate follows the move. The stored
position itself can only be changed the way the motor's manual describes, not
from Home Assistant.

## Remote buttons as events

The `event` platform reports every button press of a physical remote to Home
Assistant, so you can use the remote in automations. Add one block per key:

```yaml
event:
  - platform: wistar
    name: "Remote 1 stop"
    remote_address: 0xYYYYYY
    key: stop
```

| Option | Required | Description |
|--------|----------|-------------|
| `remote_address` | yes | your remote, same value as in the cover (a list is allowed) |
| `key` | yes | `up`, `stop` or `down` |
| `hold_time` | optional | from when a press counts as long, default `400ms` |

| Event type | Meaning |
|------------|---------|
| `single_press` | short press, reported shortly after release |
| `long_press_start` | the key is being held |
| `long_press_end` | the key was released after a long press |

These are Home Assistant's standard button events, so the button triggers work
with them (Home Assistant 2026.12 or later):

```yaml
triggers:
  - trigger: button.held
    target:
      entity_id: event.remote_1_stop
```

The remote still controls the shutter as before; the events come on top.

## Measuring the travel times

Instead of timing the shutter with a stopwatch, let the ESP measure it. Add
`calibration_status` to the cover and a button with the `wistar.calibrate` action:

```yaml
cover:
  - platform: wistar
    # ...
    open_duration: 25s         # starting values, still required
    close_duration: 25s
    calibration_status:
      name: "Shutter 1 travel time"

button:
  - platform: template
    name: "Shutter 1 calibrate"
    on_press:
      - wistar.calibrate: rollo1
```

1. Press the button. The shutter closes. Press again once it is fully closed.
2. The shutter opens. Press again once it is fully open.
3. The shutter closes. Press again once it is fully closed. Done.

- `calibration_status` tells you the next step and then shows the result (the
  texts are in German).
- STOP or any other command cancels; the previous times stay in effect. A step
  that takes longer than 3 minutes cancels as well.
- The result is stored in flash and takes precedence over the YAML values until
  you change `open_duration` or `close_duration` there.
- Check `favorite_position` afterwards, since the percentage depends on the times.

## Config options (`cover:` platform `wistar`)

| Option | Required | Description |
|--------|----------|-------------|
| `address` | yes | 24-bit, must end in `0xFF` (`0xXXXXFF`, invent the 4 digits for `XXXX`). The ESP's **own** transmit identity. Unique per shutter, different from your real remote. |
| `transmitter_id` | yes | your `remote_transmitter` id |
| `remote_address` | optional | 24-bit identity of your **physical** remote to listen for (`0xYYYYYY`, 6 digits from the log). Enables live state sync. Any value — no `0xFF` requirement. A list listens to several remotes. |
| `open_duration` / `close_duration` | optional | both or neither; enables the 0–100 % position estimate |
| `favorite_position` | optional | percentage, e.g. `23%`: the position stored in the motor that a long STOP on the remote moves to. Needs `open_duration` / `close_duration`. |
| `favorite_hold_time` | optional | how long STOP must be held to count as long, default `400ms` |
| `calibration_status` | optional | text sensor that guides through [measuring the travel times](#measuring-the-travel-times) and shows the result |
| `favorite_number` | optional | slider for `favorite_position` in Home Assistant, separate for each shutter ([details](#setting-the-percentage-in-home-assistant)) |
| `remote_status` | optional | text sensor for [learning remotes](#learning-remotes-with-a-button), lists the known ones |
| `initial_counter` | optional | default `0x80` |

## Notes

- `address` must end in `FF`. Other values pair but most commands get ignored.
  `remote_address` (receive only) has no such restriction — use the exact value
  from the log.
- Receive runs on the same GDO0 pin as transmit (`allow_other_uses: true` on the
  `cc1101` `gdo0_pin`, the `remote_transmitter` pin and the `remote_receiver`
  pin). `begin_tx` / `begin_rx` flip the direction; `on_boot` starts in RX.
- Position is time-based and `assumed_state`. Fully open/close to re-sync.
- Frequency: `433.92MHz`. If a motor is stubborn, try `433.922MHz`.
- The rolling-code counter is stored in flash (survives reboot/OTA). In versions
  before December 29, 2026 it restarted after a reboot for addresses from
  `0x800000` up, because it shared its storage slot with the position.

## Credits & license

- Protocol, timings and rolling-code logic: **bricodx** —
  [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT)
- ESPHome component: this repository

MIT License — see [LICENSE](LICENSE).
