#pragma once
#include "esphome/core/defines.h"
#ifdef USE_EVENT
#include <cstdint>
#include <vector>
#include "esphome/core/component.h"
#include "esphome/components/event/event.h"
#include "wistar.h"

namespace esphome {
namespace wistar {

// Meldet Tastendrücke EINER Taste einer physischen Fernbedienung als
// Event-Entität an Home Assistant:
//   single_press     kurz gedrückt (gemeldet beim Loslassen)
//   long_press_start Taste wird gehalten (ab hold_time)
//   long_press_end   Taste nach langem Druck losgelassen
class WistarRemoteEvent : public event::Event, public Component, public WistarRemoteListener {
 public:
  void add_remote_address(uint32_t a) { this->remote_addresses_.push_back(a); }
  void set_key(uint8_t command) { this->key_ = command; }
  void set_hold_time(uint32_t ms) { this->hold_time_ = ms; }

  void setup() override { wistar_register_listener(this); }
  void loop() override;
  void dump_config() override;
  bool on_remote_frame(uint8_t command, uint32_t from) override;

 protected:
  void finish_press_();

  std::vector<uint32_t> remote_addresses_;
  uint8_t key_{0};
  uint32_t hold_time_{400};
  bool pressed_{false};
  bool long_sent_{false};
  uint32_t from_{0};
  uint32_t first_time_{0};
  uint32_t last_time_{0};
};

}  // namespace wistar
}  // namespace esphome
#endif  // USE_EVENT
