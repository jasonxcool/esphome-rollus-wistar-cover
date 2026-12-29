#include "wistar_event.h"
#ifdef USE_EVENT
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace wistar {

static const char *const TAG = "wistar.event";

bool WistarRemoteEvent::on_remote_frame(uint8_t command, uint32_t from) {
  bool known = false;
  for (auto a : this->remote_addresses_)
    known |= (a == from);
  if (!known || command != this->key_)
    return known;

  const uint32_t now = millis();
  if (this->pressed_ && (this->from_ != from || now - this->last_time_ >= RELEASE_GAP_MS))
    this->finish_press_();  // war schon losgelassen, nur noch nicht gemeldet
  if (!this->pressed_) {
    this->pressed_ = true;
    this->long_sent_ = false;
    this->from_ = from;
    this->first_time_ = now;
  }
  this->last_time_ = now;
  if (!this->long_sent_ && now - this->first_time_ >= this->hold_time_) {
    this->long_sent_ = true;
    this->trigger("long_press_start");
  }
  return true;
}

void WistarRemoteEvent::finish_press_() {
  this->pressed_ = false;
  this->trigger(this->long_sent_ ? "long_press_end" : "single_press");
}

void WistarRemoteEvent::loop() {
  if (this->pressed_ && millis() - this->last_time_ >= RELEASE_GAP_MS)
    this->finish_press_();
}

void WistarRemoteEvent::dump_config() {
  ESP_LOGCONFIG(TAG, "Wistar Fernbedienungs-Taste 0x%02X, lang ab %u ms", this->key_,
                static_cast<unsigned>(this->hold_time_));
}

}  // namespace wistar
}  // namespace esphome
#endif  // USE_EVENT
