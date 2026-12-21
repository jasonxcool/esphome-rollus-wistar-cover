#pragma once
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
  void recompute_position_();
  void save_position_();

  remote_transmitter::RemoteTransmitterComponent *transmitter_{nullptr};
  uint32_t address_{0};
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
};

template<typename... Ts> class WistarPairAction : public Action<Ts...> {
 public:
  explicit WistarPairAction(WistarCover *cover) : cover_(cover) {}
  void play(Ts... x) override { this->cover_->pair(); }

 protected:
  WistarCover *cover_;
};

}  // namespace wistar
}  // namespace esphome
