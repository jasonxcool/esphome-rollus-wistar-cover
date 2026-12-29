// Wistar-Protokoll (nach bricodx/wistar-volet-mqtt, MIT) – nur Telegrammaufbau.
// Keine Hardware-/SPI-Abhängigkeit; das Funkmodul ist ESPHomes eingebaute
// cc1101-Komponente, gesendet wird über remote_transmitter (RMT).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace esphome {
namespace wistar {

// Kommando-Byte = Bitmaske der Tasten
static const uint8_t CMD_HAUT = 0x80;       // AUF
static const uint8_t CMD_STOP = 0x40;       // STOPP
static const uint8_t CMD_BAS = 0x20;        // AB
static const uint8_t CMD_APPAIRAGE = 0xA0;  // AUF+AB (Anlernen)

// CRC-8/SMBUS (Polynom 0x07, init 0x00)
uint8_t crc8(const uint8_t *data, size_t n);

// Baut die 8 Telegramm-Bytes o[8] für (Kommando, 24-bit-Adresse, Zähler).
void build_frame(uint8_t command, uint32_t address, uint8_t counter, uint8_t o[8]);

// Solange eine Taste gehalten wird, kommt etwa alle 58 ms ein Telegramm. Erst
// eine längere Pause bedeutet, dass die Taste losgelassen wurde.
static const uint32_t RELEASE_GAP_MS = 250;

// Wird bei jedem gültigen Telegramm einer Fernbedienung aufgerufen.
// Rückgabe: true, wenn die Fernbedienung bekannt ist.
class WistarRemoteListener {
 public:
  virtual bool on_remote_frame(uint8_t command, uint32_t from) = 0;
};
void wistar_register_listener(WistarRemoteListener *listener);

// Empfänger-Einsprung für remote_receiver (Definition in wistar_cover.cpp).
// Hier deklariert, weil wistar.h in der generierten main.cpp sichtbar ist.
void wistar_feed_rx(const std::vector<int32_t> &pulses);

}  // namespace wistar
}  // namespace esphome
