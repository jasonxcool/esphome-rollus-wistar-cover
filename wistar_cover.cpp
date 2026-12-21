#include "wistar_cover.h"
#include "esphome/core/log.h"

namespace esphome {
namespace wistar {

static const char *const TAG = "wistar.cover";

// Timings (µs), aus dem Originalprojekt. Nicht ändern.
static const int TE_HAUT = 402;
static const int TE_BAS = 400;
static const int PREAMBULE_PAIRES = 220;
static const int SILENCE_APRES_PREAMBULE = 4060;
static const int SILENCE_ENTRE_TRAMES = 6190;
static const int REPETITIONS = 4;

static void append_level(remote_base::RawTimings &t, bool on, int us) {
  int32_t v = on ? us : -us;
  if (!t.empty() && ((t.back() > 0) == on))
    t.back() += v;
  else
    t.push_back(v);
}

void WistarCover::setup() {
  uint32_t hash = 0x57000000u | (this->address_ & 0xFFFFFF);
  this->pref_ = global_preferences->make_preference<uint8_t>(hash);
  uint8_t stored;
  if (this->pref_.load(&stored))
    this->counter_ = stored;
  else
    this->counter_ = this->initial_counter_;

  // Letzte Position wiederherstellen (nur sinnvoll mit Laufzeiten)
  this->pos_pref_ = global_preferences->make_preference<float>(0x57800000u | (this->address_ & 0xFFFFFF));
  float pos;
  if (this->has_durations_() && this->pos_pref_.load(&pos) && pos >= 0.0f && pos <= 1.0f)
    this->position = pos;
  else
    this->position = this->has_durations_() ? cover::COVER_OPEN : 0.5f;

  this->current_operation = cover::COVER_OPERATION_IDLE;
  this->publish_state();
}

uint8_t WistarCover::next_counter_() {
  uint8_t c = this->counter_;
  this->counter_ = static_cast<uint8_t>((this->counter_ - 1) & 0xFF);
  this->pref_.save(&this->counter_);
  return c;
}

void WistarCover::save_position_() { this->pos_pref_.save(&this->position); }

void WistarCover::build_timings_(uint8_t command, uint8_t counter, remote_base::RawTimings &t) {
  uint8_t o[8];
  build_frame(command, this->address_, counter, o);
  t.clear();
  for (int i = 0; i < PREAMBULE_PAIRES; i++) {
    append_level(t, true, TE_HAUT);
    if (i < PREAMBULE_PAIRES - 1)
      append_level(t, false, TE_BAS);
  }
  append_level(t, false, SILENCE_APRES_PREAMBULE);
  for (int r = 0; r < REPETITIONS; r++) {
    append_level(t, true, TE_HAUT);
    append_level(t, false, TE_BAS);
    for (int i = 0; i < 64; i++) {
      uint8_t bit = (o[i / 8] >> (7 - (i % 8))) & 1;
      if (bit) {
        append_level(t, true, TE_HAUT);
        append_level(t, false, TE_BAS);
      } else {
        append_level(t, false, TE_BAS);
        append_level(t, true, TE_HAUT);
      }
    }
    append_level(t, false, SILENCE_ENTRE_TRAMES);
  }
}

void WistarCover::send_command_(uint8_t command, uint8_t counter) {
  if (this->transmitter_ == nullptr)
    return;
  remote_base::RawTimings timings;
  this->build_timings_(command, counter, timings);
  auto call = this->transmitter_->transmit();
  call.get_data()->set_data(timings);
  call.get_data()->set_carrier_frequency(0);
  call.set_send_times(1);
  call.perform();
}

cover::CoverTraits WistarCover::get_traits() {
  auto traits = cover::CoverTraits();
  traits.set_is_assumed_state(true);  // einseitig: keine echte Rückmeldung
  traits.set_supports_position(this->has_durations_());
  traits.set_supports_tilt(false);
  traits.set_supports_stop(true);
  return traits;
}

void WistarCover::recompute_position_() {
  if (this->current_operation == cover::COVER_OPERATION_IDLE)
    return;
  const uint32_t now = millis();
  const float dt = (now - this->last_recompute_time_) / 1000.0f;
  this->last_recompute_time_ = now;
  if (this->current_operation == cover::COVER_OPERATION_OPENING)
    this->position += dt / (this->open_duration_ / 1000.0f);
  else if (this->current_operation == cover::COVER_OPERATION_CLOSING)
    this->position -= dt / (this->close_duration_ / 1000.0f);
  this->position = clamp(this->position, 0.0f, 1.0f);
}

void WistarCover::start_direction_(cover::CoverOperation dir) {
  switch (dir) {
    case cover::COVER_OPERATION_IDLE:
      this->send_command_(CMD_STOP, this->next_counter_());
      break;
    case cover::COVER_OPERATION_OPENING:
      this->send_command_(CMD_HAUT, this->next_counter_());
      break;
    case cover::COVER_OPERATION_CLOSING:
      this->send_command_(CMD_BAS, this->next_counter_());
      break;
    default:
      return;
  }
  this->current_operation = dir;
  this->last_recompute_time_ = millis();
  this->last_publish_time_ = millis();
  this->publish_state();
}

void WistarCover::loop() {
  if (this->current_operation == cover::COVER_OPERATION_IDLE)
    return;

  this->recompute_position_();

  const bool reached =
      (this->current_operation == cover::COVER_OPERATION_OPENING && this->position >= this->target_position_) ||
      (this->current_operation == cover::COVER_OPERATION_CLOSING && this->position <= this->target_position_);

  if (reached) {
    this->position = this->target_position_;
    const bool is_endstop = (this->target_position_ <= cover::COVER_CLOSED || this->target_position_ >= cover::COVER_OPEN);
    if (is_endstop) {
      // Motor stoppt selbst an der Endlage – kein STOPP-Funk nötig.
      this->current_operation = cover::COVER_OPERATION_IDLE;
    } else {
      // Zwischenposition erreicht: aktiv stoppen.
      this->start_direction_(cover::COVER_OPERATION_IDLE);
      this->current_operation = cover::COVER_OPERATION_IDLE;
    }
    this->save_position_();
    this->publish_state();
    return;
  }

  if (millis() - this->last_publish_time_ > 1000) {
    this->last_publish_time_ = millis();
    this->publish_state();
  }
}

void WistarCover::control(const cover::CoverCall &call) {
  if (call.get_stop()) {
    this->start_direction_(cover::COVER_OPERATION_IDLE);
    this->current_operation = cover::COVER_OPERATION_IDLE;
    this->save_position_();
    this->publish_state();
    ESP_LOGI(TAG, "STOPP  adresse=0x%06X", static_cast<unsigned>(this->address_));
    return;
  }

  if (!call.get_position().has_value())
    return;

  const float target = *call.get_position();

  // Ohne Laufzeiten: altes, optimistisches Verhalten (nur auf/zu, keine Position).
  if (!this->has_durations_()) {
    if (target >= 0.5f) {
      this->send_command_(CMD_HAUT, this->next_counter_());
      this->position = cover::COVER_OPEN;
      ESP_LOGI(TAG, "AUF    adresse=0x%06X", static_cast<unsigned>(this->address_));
    } else {
      this->send_command_(CMD_BAS, this->next_counter_());
      this->position = cover::COVER_CLOSED;
      ESP_LOGI(TAG, "AB     adresse=0x%06X", static_cast<unsigned>(this->address_));
    }
    this->publish_state();
    return;
  }

  // Mit Laufzeiten: Richtung bestimmen und losfahren.
  if (target == this->position) {
    this->publish_state();
    return;
  }
  this->target_position_ = target;
  auto dir =
      (target > this->position) ? cover::COVER_OPERATION_OPENING : cover::COVER_OPERATION_CLOSING;
  this->start_direction_(dir);
  ESP_LOGI(TAG, "%s -> Ziel %.0f%%  adresse=0x%06X",
           dir == cover::COVER_OPERATION_OPENING ? "AUF" : "AB", target * 100.0f,
           static_cast<unsigned>(this->address_));
}

void WistarCover::pair() {
  uint8_t c1 = this->next_counter_();
  this->send_command_(CMD_APPAIRAGE, c1);
  ESP_LOGI(TAG, "ANLERNEN gestartet  adresse=0x%06X", static_cast<unsigned>(this->address_));
  uint8_t c2 = this->next_counter_();
  this->set_timeout("wistar_pair_stop", 1500, [this, c2]() {
    this->send_command_(CMD_STOP, c2);
    ESP_LOGI(TAG, "ANLERNEN fertig     adresse=0x%06X", static_cast<unsigned>(this->address_));
  });
}

void WistarCover::dump_config() {
  ESP_LOGCONFIG(TAG, "Wistar Cover '%s': adresse=0x%06X, Position=%s", this->get_name().c_str(),
                static_cast<unsigned>(this->address_), this->has_durations_() ? "zeitbasiert" : "optimistisch");
}

}  // namespace wistar
}  // namespace esphome
