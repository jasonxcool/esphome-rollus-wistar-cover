# ESPHome Wistar Cover (Deutsch)

**Wistar**-Rollläden (433 MHz) nativ aus **Home Assistant über ESPHome** steuern —
mit einem ESP32 + CC1101-Funkmodul. Kein MQTT-Broker, keine Arduino-Bibliothek:
Der ESP meldet sich als zusätzliche Wistar-Fernbedienung an, deine Original-
Fernbedienung funktioniert weiter — und der ESP **hört diese Fernbedienung auch
mit**, sodass ein Druck auf die physische FB den Zustand in Home Assistant in
Echtzeit aktualisiert.

> Basiert auf dem von **bricodx** entschlüsselten Protokoll in
> [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT).
> Dieses Projekt portiert das als native **ESPHome External Component**
> (eingebautes `cc1101` + `remote_transmitter` + `remote_receiver`,
> ESP-IDF-Framework) und ergänzt eine `cover`-Entität mit optionaler
> zeitbasierter Positionsanzeige und **bidirektionaler Synchronisierung** mit der
> physischen Fernbedienung — alles auf **einem einzigen GDO0-Pin**.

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
- ✅ **Hört die physische Fernbedienung mit** — ein Druck darauf aktualisiert
  Zustand/Position in HA live (`remote_address` setzen), **auf demselben einen
  GDO0-Pin**
- ✅ Mehrere Fernbedienungen pro Rollladen (`remote_address` nimmt eine Liste an)
- ✅ Erkennt **langes STOPP** auf der Fernbedienung und führt die Fahrt in die im
  Motor gespeicherte Position mit (`favorite_position`)
- ✅ Optionale **Positionsanzeige** (0–100 %) aus gemessenen Laufzeiten
- ✅ Ein ESP steuert viele Rollläden (je ein `cover:`-Block)
- ✅ Eingebauter **Sniffer**: eine unbekannte FB drücken → das Log zeigt die
  fertige `remote_address`-Zeile zum Kopieren
- ⚠️ Der Motor selbst meldet keine Position; der 0–100 %-Wert ist eine
  **zeitbasierte Schätzung** (`assumed_state`) und kann driften — einmal ganz
  auf/zu fahren synchronisiert sie.

## Hardware

| Teil | Hinweis |
|------|---------|
| ESP32 (beliebig, auch **ESP32-C3**) | ESP-IDF-Framework |
| CC1101 **433 MHz** | nur 3,3 V, **nicht** 5 V |
| Antenne | **Pflicht** — Spirale oder 17,3 cm Draht |

### Verkabelung: ESP32 ↔ CC1101

Das CC1101 wird über **SPI** (4 Leitungen) plus **GDO0** für die Funkdaten und
die Stromversorgung angeschlossen. **Nur 3,3 V — niemals 5 V.** Kein
Pegelwandler nötig. **GDO0 trägt Senden und Empfangen zugleich** —
`cc1101.begin_tx` / `begin_rx` schalten die Pin-Richtung um, sodass das Mithören
der Fernbedienung **keinen zusätzlichen Draht** braucht (GDO2 bleibt frei).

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
| GDO0 | Sende- **und** Empfangsdaten (OOK) | 3 |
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

### Platzhalter bei den Adressen ersetzen

Die Adressen in dieser README und in `example.yaml` sind Platzhalter. ESPHome
meldet einen Fehler, bis du die Buchstaben durch Hex-Ziffern (`0`–`9`, `A`–`F`)
ersetzt:

| Platzhalter | Ersetzen durch |
|-------------|----------------|
| `0xXXXXFF` (`address`) | Denk dir für `XXXX` 4 Hex-Ziffern aus und lass das `FF` stehen. Nimm für jeden Rollladen einen anderen Wert und ändere ihn nach dem Anlernen nicht mehr, sonst musst du neu anlernen. |
| `0xYYYYYY`, `0xZZZZZZ` (`remote_address`) | Die 6 Ziffern deiner eigenen Fernbedienung. Lass die Option beim ersten Flashen weg, drück eine Taste der Fernbedienung und übernimm den Wert hinter `rxaddr` aus dem Log ([Details](#fernbedienung-mithören-zustands-sync)). |

## Anlernen

Der ESP meldet sich als zusätzlicher Sender an (Kopier-Methode), das Original
bleibt gültig:

1. An der **Original-Fernbedienung**: **AUF + AB gleichzeitig** drücken.
2. Innerhalb von 10 s: **8× STOPP** → der Rollladen wackelt (Zusatz-Modus).
3. Innerhalb von 10 s: in Home Assistant den **„… anlernen"**-Knopf drücken →
   der Rollladen wackelt erneut = angelernt.

## Fernbedienung mithören (Zustands-Sync)

Der ESP **hört** auch auf GDO0 mit. Drückst du deine physische Fernbedienung,
dekodiert der ESP das Telegramm, prüft die CRC-8 und — wenn die Identität der FB
zu einer konfigurierten `remote_address` passt — spiegelt er die Fahrt nach Home
Assistant (auf / stopp / zu + Position), **ohne selbst zu senden**.

Wichtig: Deine physische FB hat eine **eigene** Identität, verschieden von der
`address`, unter der der ESP sendet — der Motor kennt beide einfach als getrennte
Fernbedienungen. Dadurch kein Zähler-Konflikt: beide laufen unabhängig.

**So findest du deine `remote_address`:**

1. Mit verdrahtetem `remote_receiver` flashen (siehe oben) und das ESPHome-Log öffnen.
2. Eine Taste der physischen FB drücken. Der Sniffer gibt aus:
   ```
   [wistar.rx] Frame .. .. .. | CRC=OK cmd=0x80 ... rxaddr=0xYYYYYY
   [wistar.rx] Unbekannte FB -> rxaddr: 0xYYYYYY | Taste: AUF
   [wistar.rx] >>> Beim passenden cover 'remote_address: 0xYYYYYY' eintragen.
   ```
3. Diesen `rxaddr`-Wert (6 Hex-Ziffern statt `YYYYYY`) als `remote_address:` beim Rollladen eintragen und neu flashen.

Jetzt aktualisiert ein Druck auf die FB Home Assistant live. Jeder Rollladen kann
seine eigene FB mithören; die 4-Kanal-Fernbedienungen senden je Kanal eine andere Identität.

**Mehrere Fernbedienungen für einen Rollladen:** als Liste angeben, dann wird
jede davon gespiegelt:

```yaml
    remote_address: [0xYYYYYY, 0xZZZZZZ]
```

## Langes STOPP (gespeicherte Position)

Hältst du STOPP auf der Fernbedienung gedrückt, fährt der Motor in eine Position,
die im Motor selbst gespeichert ist. Die Fernbedienung wiederholt dabei nur das
normale STOPP-Telegramm (etwa alle 58 ms), und der Motor meldet nicht, wohin er
fährt. Trägst du die Position ein, führt Home Assistant die Fahrt mit:

```yaml
    open_duration: 25s
    close_duration: 25s
    favorite_position: 23%
```

- Ab `favorite_hold_time` (Standard `400ms`) gilt STOPP als lang, die Anzeige
  läuft dann bis `favorite_position`. Der ESP sendet dabei nichts.
- Kurzes STOPP hält weiterhin nur an, auch während dieser Fahrt.
- So findest du den Wert: Rollladen ganz auffahren, STOPP halten und schätzen,
  wie weit er am Ende offen ist (0 % = zu, 100 % = auf).
- Ohne `favorite_position` zählt langes STOPP wie kurzes.
- Läuft die Anzeige schon bei etwas längerem Tippen los, der Rollladen aber
  nicht, `favorite_hold_time` erhöhen.

Das spiegelt nur die Fernbedienung. Die gespeicherte Position lässt sich aus
Home Assistant weder ändern noch anfahren.

## Konfig-Optionen (`cover:`-Platform `wistar`)

| Option | Pflicht | Beschreibung |
|--------|---------|--------------|
| `address` | ja | 24-Bit, muss auf `0xFF` enden (`0xXXXXFF`, die 4 Ziffern für `XXXX` denkst du dir aus). Die **eigene** Sende-Identität des ESP. Je Rollladen eindeutig, anders als deine echte Fernbedienung. |
| `transmitter_id` | ja | die ID deines `remote_transmitter` |
| `remote_address` | optional | 24-Bit-Identität deiner **physischen** FB zum Mithören (`0xYYYYYY`, 6 Ziffern aus dem Log). Aktiviert den Live-Zustands-Sync. Beliebiger Wert — keine `0xFF`-Pflicht. Eine Liste hört mehrere FBs mit. |
| `open_duration` / `close_duration` | optional | beide oder keine; aktiviert die 0–100 %-Positionsschätzung |
| `favorite_position` | optional | Prozentwert, z. B. `23%`: die im Motor gespeicherte Position, die langes STOPP auf der FB anfährt. Braucht `open_duration` / `close_duration`. |
| `favorite_hold_time` | optional | ab welcher Haltedauer STOPP als lang gilt, Standard `400ms` |
| `initial_counter` | optional | Standard `0x80` |

## Hinweise

- `address` muss auf `FF` enden, sonst lernt der Motor an, ignoriert aber die meisten Befehle.
  `remote_address` (nur Empfang) hat diese Einschränkung nicht — nimm den exakten Wert aus dem Log.
- Empfang läuft auf demselben GDO0-Pin wie Senden (`allow_other_uses: true` bei
  `cc1101` `gdo0_pin`, beim `remote_transmitter`-Pin und beim `remote_receiver`-Pin).
  `begin_tx` / `begin_rx` schalten die Richtung; `on_boot` startet im Empfang.
- Position ist zeitbasiert und `assumed_state`. Zum Synchronisieren einmal ganz auf/zu.
- Frequenz `433.92MHz`. Falls ein Motor zickt, `433.922MHz` probieren.
- Der Rolling-Code-Zähler liegt im Flash (übersteht Neustart/OTA).

## Credits & Lizenz

- Protokoll, Timings und Rolling-Code-Logik: **bricodx** —
  [wistar-volet-mqtt](https://github.com/bricodx/wistar-volet-mqtt) (MIT)
- ESPHome-Komponente: dieses Repository

MIT-Lizenz — siehe [LICENSE](LICENSE).
