#pragma once
#include <vector>
#include <cstdint>
#include "esphome/core/defines.h"
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/cover/cover.h"
#include "esphome/components/remote_transmitter/remote_transmitter.h"
#include "esphome/components/remote_base/remote_base.h"
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#include "wistar.h"

namespace esphome {
namespace wistar {

enum CalibrationStep : uint8_t {
  CALIBRATION_OFF,
  CALIBRATION_GO_CLOSED,      // Startpunkt herstellen: ganz zu
  CALIBRATION_MEASURE_OPEN,   // Zeit von ganz zu bis ganz auf
  CALIBRATION_MEASURE_CLOSE,  // Zeit von ganz auf bis ganz zu
};

// Gemessene Laufzeiten im Flash. Die YAML-Werte liegen daneben: Werden sie
// später geändert, gilt wieder die YAML.
struct StoredDurations {
  uint32_t yaml_open;
  uint32_t yaml_close;
  uint32_t open;
  uint32_t close;
};

// In Home Assistant eingestellte Lieblingsposition, gleiches Prinzip.
struct StoredFavorite {
  float yaml;
  float value;
};

// Per Knopf angelernte Fernbedienungen (0 = freier Platz).
static constexpr size_t MAX_LEARNED_REMOTES = 8;
struct StoredRemotes {
  uint32_t address[MAX_LEARNED_REMOTES];
};

class WistarCover : public cover::Cover, public Component {
 public:
  static constexpr int SHORT_PRESS_FRAMES = 4;   // kurzer Tastendruck
  static constexpr int LONG_PRESS_FRAMES = 12;   // langer Tastendruck (ab 8)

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
    for (auto r : this->learned_.address)
      if (r != 0 && r == a)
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

#ifdef USE_TEXT_SENSOR
  void set_calibration_status(text_sensor::TextSensor *s) { this->calibration_status_ = s; }
  void set_remote_status(text_sensor::TextSensor *s) { this->remote_status_ = s; }
#endif
#ifdef USE_NUMBER
  void set_favorite_number(number::Number *n) { this->favorite_number_ = n; }
#endif
  // Lieblingsposition aus Home Assistant ändern (0..1), bleibt gespeichert.
  void change_favorite_position(float p);

  // Anlernen: AUF+AB, dann 1,5 s später STOPP.
  void pair();
  // Langes STOPP senden: Motor fährt in seine gespeicherte Position.
  void go_favorite();
  // Laufzeiten einmessen: startet bzw. schaltet einen Schritt weiter.
  void calibrate();

  // Fernbedienung anlernen: Das nächste empfangene Telegramm wird übernommen.
  void learn_remote();
  void forget_remotes();
  // Vom Decoder vor der Zuordnung aufgerufen.
  void offer_remote(uint32_t from);

 protected:
  uint8_t next_counter_();
  void send_command_(uint8_t command, uint8_t counter, int repetitions = SHORT_PRESS_FRAMES);
  void build_timings_(uint8_t command, uint8_t counter, int repetitions, remote_base::RawTimings &out);
  // Bricht Einmessen und eine noch ausstehende Lieblingsfahrt ab.
  void cancel_pending_();
  void start_favorite_tracking_();
  void set_status_(const std::string &text);
  void load_durations_();
  void load_favorite_();
  void load_remotes_();
  void set_remote_status_(const std::string &text);
  std::string known_remotes_() const;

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

  // Gesendete Lieblingsfahrt: Anzeige startet erst, wenn der Motor losfährt.
  bool favorite_pending_{false};
  uint32_t favorite_sent_time_{0};

  // Einmessen
  CalibrationStep calibration_{CALIBRATION_OFF};
  uint32_t calibration_start_{0};
  uint32_t measured_open_{0};
  uint32_t yaml_open_duration_{0};
  uint32_t yaml_close_duration_{0};
  ESPPreferenceObject dur_pref_;

  // Regler für die Lieblingsposition
  float yaml_favorite_position_{-1.0f};
  ESPPreferenceObject fav_pref_;

  // Angelernte Fernbedienungen
  bool learning_{false};
  uint32_t learn_start_{0};
  StoredRemotes learned_{};
  ESPPreferenceObject remotes_pref_;
#ifdef USE_NUMBER
  number::Number *favorite_number_{nullptr};
#endif
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *calibration_status_{nullptr};
  text_sensor::TextSensor *remote_status_{nullptr};
#endif
};

#ifdef USE_NUMBER
// Regler für die Lieblingsposition eines Rollladens (0-100 %).
class WistarFavoriteNumber : public number::Number {
 public:
  void set_cover(WistarCover *cover) { this->cover_ = cover; }

 protected:
  void control(float value) override { this->cover_->change_favorite_position(value / 100.0f); }
  WistarCover *cover_{nullptr};
};
#endif

// --- Empfänger (RX) ---------------------------------------------------------
// Registriert ein Cover beim globalen Decoder (ruft jedes Cover in setup() auf).
void wistar_register_cover(WistarCover *cover);
// Markiert, dass gerade gesendet wird – unterdrückt kurz das Mithören der
// eigenen Aussendung.
void wistar_note_tx(uint32_t duration_ms);
// Verarbeitet rohe Pulse von remote_receiver (on_raw). Erkennt Sync-Lücke,
// dekodiert 64 Manchester-Bits, prüft CRC-8 und steuert bei Treffer das
// passende Cover an. Wird aus der YAML via Lambda aufgerufen.
void wistar_feed_rx(const std::vector<int32_t> &pulses);

template<typename... Ts> class WistarPairAction : public Action<Ts...> {
 public:
  explicit WistarPairAction(WistarCover *cover) : cover_(cover) {}
  void play(const Ts &...x) override { this->cover_->pair(); }

 protected:
  WistarCover *cover_;
};

template<typename... Ts> class WistarFavoriteAction : public Action<Ts...> {
 public:
  explicit WistarFavoriteAction(WistarCover *cover) : cover_(cover) {}
  void play(const Ts &...x) override { this->cover_->go_favorite(); }

 protected:
  WistarCover *cover_;
};

template<typename... Ts> class WistarCalibrateAction : public Action<Ts...> {
 public:
  explicit WistarCalibrateAction(WistarCover *cover) : cover_(cover) {}
  void play(const Ts &...x) override { this->cover_->calibrate(); }

 protected:
  WistarCover *cover_;
};

template<typename... Ts> class WistarLearnRemoteAction : public Action<Ts...> {
 public:
  explicit WistarLearnRemoteAction(WistarCover *cover) : cover_(cover) {}
  void play(const Ts &...x) override { this->cover_->learn_remote(); }

 protected:
  WistarCover *cover_;
};

template<typename... Ts> class WistarForgetRemotesAction : public Action<Ts...> {
 public:
  explicit WistarForgetRemotesAction(WistarCover *cover) : cover_(cover) {}
  void play(const Ts &...x) override { this->cover_->forget_remotes(); }

 protected:
  WistarCover *cover_;
};

}  // namespace wistar
}  // namespace esphome
