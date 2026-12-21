# ESPHome Wistar Cover (Deutsch)

**Wistar**-Rollläden (433 MHz) nativ aus **Home Assistant über ESPHome** steuern —
mit einem ESP32 + CC1101-Funkmodul. Kein MQTT-Broker, keine Arduino-Bibliothek:
Der ESP meldet sich als zusätzliche Wistar-Fernbedienung an, deine Original-
Fernbedienung funktioniert weiter.

> Basiert auf dem von **bricodx** entschlüsselten Protokoll in
> [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT).
> Dieses Projekt portiert das als native **ESPHome External Component**
> (eingebautes `cc1101` + `remote_transmitter`, ESP-IDF-Framework) und ergänzt
> eine `cover`-Entität mit optionaler zeitbasierter Positionsanzeige.

*Unabhängiges Projekt, nicht mit Wistar verbunden.*

---

## Welche Rollläden?

Wistar-Rohrmotoren und baugleiche Marken, 433,92/433,93 MHz mit KeeLoq-artigem
Rolling Code. Verkauft u. a. als:

- **Wistar** (WSRE-/WSER-Serie)
- **Rollus** (z. B. Fernbedienung PILR-4, Platine `WSRE102-N`) — **getestet**;
  in Deutschland vertrieben über [rolladenplanet.de](https://www.rolladenplanet.de)
- **FORTIA** (Castorama)
- **Alpha Motors** (WSRE/RE301) und weitere WSRE-Klone

Getestet: **Rollus PILR-4 / WSRE102-N** auf einem **ESP32-C3** + CC1101.
bricodx' Original lief mit einer **WSRE1101N**. Andere Wistar-Modelle gehen sehr
wahrscheinlich auch; Rückmeldungen willkommen.

## Was es kann / nicht kann

- ✅ Auf / Stopp / Zu aus Home Assistant (native ESPHome-API, kein MQTT)
- ✅ Anmeldung als **zusätzlicher** Sender (Original-Fernbedienung bleibt gültig)
- ✅ Optionale **Positionsanzeige** (0–100 %) aus gemessenen Laufzeiten
- ✅ Ein ESP steuert viele Rollläden (je ein `cover:`-Block)
- ❌ **Nur Senden** — der Motor meldet keine echte Position; die Anzeige ist eine
  Schätzung und kann driften. Einmal ganz auf/zu fahren synchronisiert sie.

## Hardware

| Teil | Hinweis |
|------|---------|
| ESP32 (beliebig, auch **ESP32-C3**) | ESP-IDF-Framework |
| CC1101 **433 MHz** | nur 3,3 V, **nicht** 5 V |
| Antenne | **Pflicht** — Spirale oder 17,3 cm Draht |

### Verkabelung: ESP32 ↔ CC1101

Das CC1101 wird über **SPI** (4 Leitungen) plus **GDO0** für die Sendedaten und
die Stromversorgung angeschlossen. **Nur 3,3 V — niemals 5 V.** Kein
Pegelwandler nötig.

Beispiel für einen **ESP32-C3 Super Mini** (für andere Boards die GPIOs in der
YAML anpassen; die Namen müssen passen, die GPIO-Nummern sind frei wählbar):

| CC1101-Pin | Signal | ESP32-C3 GPIO |
|------------|--------|---------------|
| VCC  | 3,3 V | **3V3** (nicht 5V) |
| GND  | Masse | GND |
| SCK  | SPI-Takt | 4 |
| MISO (SO) | SPI Dateneingang | 5 |
| MOSI (SI) | SPI Datenausgang | 6 |
| CSN  | SPI Chip-Select | 7 |
| GDO0 | Sendedaten (OOK) | 3 |
| GDO2 | — | nicht verbunden |

Bei den verbreiteten 8-Pin-CC1101-Modulen ist die Reihenfolge meist
`1 GND · 2 VCC · 3 GDO0 · 4 CSN · 5 SCK · 6 MOSI · 7 MISO · 8 GDO2`, sie
unterscheidet sich aber je nach Hersteller — **prüfe die Beschriftung auf
deiner Platine** und verdrahte nach den Pin-*Namen*, nicht nach der Position.

**Antenne ist Pflicht:** entweder die mitgelieferte Spiralantenne oder ein
gerader **17,3 cm**-Draht (Viertelwellenlänge für 433 MHz) am Antennen-Pad.
Ohne Antenne ist die Reichweite viel zu gering zum Anlernen und Steuern.

## Installation

1. Den Ordner `components/` neben deine ESPHome-YAML legen, sodass
   `<config>/esphome/components/wistar/…` existiert.
2. Konfiguration wie in `example.yaml`. Framework muss **`esp-idf`** sein.
3. Kompilieren & flashen.
4. Gerät in Home Assistant hinzufügen (Einstellungen → Geräte & Dienste → ESPHome).

(Beispielkonfiguration siehe `example.yaml` bzw. die englische README.)

## Anlernen

Der ESP meldet sich als zusätzlicher Sender an (Kopier-Methode), das Original
bleibt gültig:

1. An der **Original-Fernbedienung**: **AUF + AB gleichzeitig** drücken.
2. Innerhalb von 10 s: **8× STOPP** → der Rollladen wackelt (Zusatz-Modus).
3. Innerhalb von 10 s: in Home Assistant den **„… anlernen"**-Knopf drücken →
   der Rollladen wackelt erneut = angelernt.

## Konfig-Optionen (`cover:`-Platform `wistar`)

| Option | Pflicht | Beschreibung |
|--------|---------|--------------|
| `address` | ja | 24-Bit, muss auf `0xFF` enden (z. B. `0xA42CFF`). Je Rollladen eindeutig, anders als deine echte Fernbedienung. |
| `transmitter_id` | ja | die ID deines `remote_transmitter` |
| `open_duration` / `close_duration` | optional | beide oder keine; aktiviert die 0–100 %-Positionsschätzung |
| `initial_counter` | optional | Standard `0x80` |

## Hinweise

- `address` muss auf `FF` enden, sonst lernt der Motor an, ignoriert aber die meisten Befehle.
- Position ist zeitbasiert und `assumed_state`. Zum Synchronisieren einmal ganz auf/zu.
- Frequenz `433.92MHz`. Falls ein Motor zickt, `433.922MHz` probieren.
- Der Rolling-Code-Zähler liegt im Flash (übersteht Neustart/OTA).

## Credits & Lizenz

- Protokoll, Timings und Rolling-Code-Logik: **bricodx** —
  [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT)
- ESPHome-Komponente: dieses Repository

MIT-Lizenz — siehe [LICENSE](LICENSE).
