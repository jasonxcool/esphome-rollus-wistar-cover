#pragma once
#include <vector>
#include <cstdint>
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/cover/cover.h"
#include "esphome/components/remote_transmitter/remote_transmitter.h"
#include "esphome/components/remote_base/remote_base.h"
#include "wistar.h"

namespace esphome {
namespace wistar {

class WistarCover : public cover::Cover, public Component {
 public:
  void set_transmitter(remote_transmitter::RemoteTransmitterComponent *t) { this->transmitter_ = t; }
  void set_address(uint32_t a) { this->address_ = a; }
  void set_initial_counter(uint8_t c) {
    this->initial_counter_ = c;
    this->counter_ = c;
  }
  void set_open_duration(uint32_t ms) { this->open_duration_ = ms; }
  void set_close_duration(uint32_t ms) { this->close_duration_ = ms; }

  // Im Motor gespeicherte Position, die ein langes STOPP der Fernbedienung anfährt.
  void set_favorite_position(float p) { this->favorite_position_ = p; }
  void set_favorite_hold_time(uint32_t ms) { this->favorite_hold_time_ = ms; }

  uint32_t get_address() const { return this->address_; }

  void add_remote_address(uint32_t a) { this->remote_addresses_.push_back(a); }
  bool has_remote_address(uint32_t a) const {
    for (auto r : this->remote_addresses_)
      if (r == a)
        return true;
    return false;
  }

  // Wird vom Empfänger-Decoder aufgerufen, wenn ein Telegramm der physischen
  // Fernbedienung (remote_address) empfangen wurde: spiegelt die Fahrt in
  // Home Assistant, ohne selbst zu senden. Kein Zähler-Sync, weil der ESP unter
  // einer eigenen Identität (address) sendet.
  void apply_remote_command(uint8_t command, uint32_t from);

  void setup() override;
  void loop() override;
  void dump_config() override;
  cover::CoverTraits get_traits() override;
  void control(const cover::CoverCall &call) override;

  // Anlernen: AUF+AB, dann 1,5 s später STOPP.
  void pair();

 protected:
  uint8_t next_counter_();
  void send_command_(uint8_t command, uint8_t counter);
  void build_timings_(uint8_t command, uint8_t counter, remote_base::RawTimings &out);

  bool has_durations_() const { return this->open_duration_ > 0 && this->close_duration_ > 0; }
  void start_direction_(cover::CoverOperation dir);
  // Wie start_direction_, aber OHNE Funk zu senden (für empfangene FB-Befehle).
  void passive_start_(cover::CoverOperation dir, float target);
  void handle_remote_stop_(uint32_t from);
  void recompute_position_();
  void save_position_();

  remote_transmitter::RemoteTransmitterComponent *transmitter_{nullptr};
  uint32_t address_{0};
  std::vector<uint32_t> remote_addresses_;  // physische FBs zum Mithören (leer = keine)
  uint8_t initial_counter_{0x80};
  uint8_t counter_{0x80};
  ESPPreferenceObject pref_;       // Zähler (Rolling Code)
  ESPPreferenceObject pos_pref_;   // letzte Position

  // Zeitbasierte Positionsschätzung (nur aktiv, wenn Laufzeiten gesetzt sind)
  uint32_t open_duration_{0};
  uint32_t close_duration_{0};
  float target_position_{0};
  uint32_t last_recompute_time_{0};
  uint32_t last_publish_time_{0};
  // true = Fahrt wurde nur mitgehört; am Ziel wird dann NICHT gefunkt.
  bool passive_{false};

  // Langes STOPP der Fernbedienung (favorite_position_ < 0 = nicht konfiguriert)
  float favorite_position_{-1.0f};
  uint32_t favorite_hold_time_{400};
  bool stop_pressed_{false};      // zuletzt empfangener Befehl war STOPP
  bool stop_long_handled_{false}; // langer Druck wurde schon ausgewertet
  uint32_t stop_from_{0};
  uint32_t stop_first_time_{0};
  uint32_t stop_last_time_{0};
};

// --- Empfänger (RX) ---------------------------------------------------------
// Registriert ein Cover beim globalen Decoder (ruft jedes Cover in setup() auf).
void wistar_register_cover(WistarCover *cover);
// Markiert, dass gerade gesendet wird – unterdrückt kurz das Mithören der
// eigenen Aussendung.
void wistar_note_tx();
// Verarbeitet rohe Pulse von remote_receiver (on_raw). Erkennt Sync-Lücke,
// dekodiert 64 Manchester-Bits, prüft CRC-8 und steuert bei Treffer das
// passende Cover an. Wird aus der YAML via Lambda aufgerufen.
void wistar_feed_rx(const std::vector<int32_t> &pulses);

template<typename... Ts> class WistarPairAction : public Action<Ts...> {
 public:
  explicit WistarPairAction(WistarCover *cover) : cover_(cover) {}
  void play(Ts... x) override { this->cover_->pair(); }

 protected:
  WistarCover *cover_;
};

}  // namespace wistar
}  // namespace esphome
