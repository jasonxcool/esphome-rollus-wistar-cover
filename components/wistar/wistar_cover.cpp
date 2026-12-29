#include "wistar_cover.h"
#include "esphome/core/log.h"
#include <cmath>
#include <cstdio>

namespace esphome {
namespace wistar {

static const char *const TAG = "wistar.cover";

// Timings (µs), aus dem Originalprojekt. Nicht ändern.
static const int TE_HAUT = 402;
static const int TE_BAS = 400;
static const int PREAMBULE_PAIRES = 220;
static const int SILENCE_APRES_PREAMBULE = 4060;
static const int SILENCE_ENTRE_TRAMES = 6190;

// Dauer einer Aussendung (aus den Timings oben): Präambel bzw. ein Telegramm.
static const uint32_t PREAMBLE_MS = 180;
static const uint32_t FRAME_MS = 58;

// Einmessen: kürzere Fahrten sind Doppelklicks, längere wurden vergessen.
static const uint32_t CALIBRATION_MIN_MS = 3000;
static const uint32_t CALIBRATION_MAX_MS = 180000;

// So lange wartet das Anlernen auf einen Tastendruck der Fernbedienung.
static const uint32_t LEARN_TIMEOUT_MS = 30000;

static std::vector<WistarCover *> g_wistar_covers;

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

  this->load_durations_();
  this->load_favorite_();
  this->load_remotes_();

  // Letzte Position wiederherstellen (nur sinnvoll mit Laufzeiten)
  // Eigenes Präfix außerhalb der 24 Adressbits: Der frühere Schlüssel (0x578.....)
  // fiel bei Adressen ab 0x800000 mit dem des Zählers zusammen, dadurch ging der
  // Zähler beim Neustart verloren. Der alte Wert wird einmalig übernommen.
  const uint32_t addr = this->address_ & 0xFFFFFF;
  this->pos_pref_ = global_preferences->make_preference<float>(0x58000000u | addr);
  float pos;
  bool loaded = this->pos_pref_.load(&pos);
  if (!loaded) {
    loaded = global_preferences->make_preference<float>(0x57800000u | addr).load(&pos);
    if (loaded && pos >= 0.0f && pos <= 1.0f)
      this->pos_pref_.save(&pos);
  }
  if (this->has_durations_() && loaded && pos >= 0.0f && pos <= 1.0f)
    this->position = pos;
  else
    this->position = this->has_durations_() ? cover::COVER_OPEN : 0.5f;

  this->current_operation = cover::COVER_OPERATION_IDLE;
  this->publish_state();

  // Beim globalen Empfänger-Decoder registrieren, damit empfangene
  // Fernbedienungs-Telegramme diesem Cover zugeordnet werden können.
  wistar_register_cover(this);
}

uint8_t WistarCover::next_counter_() {
  uint8_t c = this->counter_;
  this->counter_ = static_cast<uint8_t>((this->counter_ - 1) & 0xFF);
  this->pref_.save(&this->counter_);
  return c;
}

void WistarCover::save_position_() { this->pos_pref_.save(&this->position); }

void WistarCover::build_timings_(uint8_t command, uint8_t counter, int repetitions,
                                 remote_base::RawTimings &t) {
  uint8_t o[8];
  build_frame(command, this->address_, counter, o);
  t.clear();
  for (int i = 0; i < PREAMBULE_PAIRES; i++) {
    append_level(t, true, TE_HAUT);
    if (i < PREAMBULE_PAIRES - 1)
      append_level(t, false, TE_BAS);
  }
  append_level(t, false, SILENCE_APRES_PREAMBULE);
  for (int r = 0; r < repetitions; r++) {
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

void WistarCover::send_command_(uint8_t command, uint8_t counter, int repetitions) {
  if (this->transmitter_ == nullptr)
    return;
  // Kurz das Mithören unterdrücken, damit wir unsere eigene Aussendung nicht
  // als "Fernbedienungs-Befehl" wieder einlesen.
  wistar_note_tx(PREAMBLE_MS + repetitions * FRAME_MS);
  remote_base::RawTimings timings;
  this->build_timings_(command, counter, repetitions, timings);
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
  this->passive_ = false;
  this->current_operation = dir;
  this->last_recompute_time_ = millis();
  this->last_publish_time_ = millis();
  this->publish_state();
}

void WistarCover::loop() {
  if (this->favorite_pending_ &&
      millis() - this->favorite_sent_time_ >= PREAMBLE_MS + this->favorite_hold_time_) {
    this->favorite_pending_ = false;
    this->start_favorite_tracking_();
  }

  if (this->learning_ && millis() - this->learn_start_ >= LEARN_TIMEOUT_MS) {
    this->learning_ = false;
    this->set_remote_status_("Nichts empfangen. " + this->known_remotes_());
  }

  if (this->calibration_ != CALIBRATION_OFF && millis() - this->calibration_start_ > CALIBRATION_MAX_MS) {
    this->cancel_pending_();
    this->recompute_position_();
    this->current_operation = cover::COVER_OPERATION_IDLE;
    this->save_position_();
    this->publish_state();
  }

  if (this->current_operation == cover::COVER_OPERATION_IDLE)
    return;

  this->recompute_position_();

  // Beim Einmessen beendet nur der Tastendruck die Fahrt, nicht die alte Laufzeit.
  const bool reached =
      this->calibration_ == CALIBRATION_OFF &&
      ((this->current_operation == cover::COVER_OPERATION_OPENING && this->position >= this->target_position_) ||
       (this->current_operation == cover::COVER_OPERATION_CLOSING && this->position <= this->target_position_));

  if (reached) {
    this->position = this->target_position_;
    const bool is_endstop = (this->target_position_ <= cover::COVER_CLOSED || this->target_position_ >= cover::COVER_OPEN);
    if (is_endstop || this->passive_) {
      // Motor stoppt selbst (Endlage bzw. gespeicherte Position nach langem
      // STOPP auf der Fernbedienung) – kein STOPP-Funk nötig.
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
  this->cancel_pending_();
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
  // Ganz auf und ganz zu werden immer gesendet, auch wenn die Schätzung dort
  // schon steht: Stimmt sie nicht, fährt der Rollladen trotzdem bis zum Anschlag.
  const bool to_open = target >= cover::COVER_OPEN;
  const bool to_closed = target <= cover::COVER_CLOSED;
  if (target == this->position && !to_open && !to_closed) {
    this->publish_state();
    return;
  }
  this->target_position_ = target;
  auto dir = (to_open || (!to_closed && target > this->position)) ? cover::COVER_OPERATION_OPENING
                                                                 : cover::COVER_OPERATION_CLOSING;
  this->start_direction_(dir);
  ESP_LOGI(TAG, "%s -> Ziel %.0f%%  adresse=0x%06X",
           dir == cover::COVER_OPERATION_OPENING ? "AUF" : "AB", target * 100.0f,
           static_cast<unsigned>(this->address_));
}

void WistarCover::pair() {
  this->cancel_pending_();
  uint8_t c1 = this->next_counter_();
  this->send_command_(CMD_APPAIRAGE, c1);
  ESP_LOGI(TAG, "ANLERNEN gestartet  adresse=0x%06X", static_cast<unsigned>(this->address_));
  uint8_t c2 = this->next_counter_();
  this->set_timeout("wistar_pair_stop", 1500, [this, c2]() {
    this->send_command_(CMD_STOP, c2);
    ESP_LOGI(TAG, "ANLERNEN fertig     adresse=0x%06X", static_cast<unsigned>(this->address_));
  });
}

// --- Lieblingsposition senden ----------------------------------------------

void WistarCover::go_favorite() {
  this->cancel_pending_();
  // Das erste STOPP hält eine laufende Fahrt an.
  this->recompute_position_();
  this->current_operation = cover::COVER_OPERATION_IDLE;
  this->send_command_(CMD_STOP, this->next_counter_(), LONG_PRESS_FRAMES);
  this->save_position_();
  this->publish_state();
  ESP_LOGI(TAG, "STOPP lang (Lieblingsposition)  adresse=0x%06X", static_cast<unsigned>(this->address_));
  if (this->favorite_position_ < 0.0f) {
    ESP_LOGW(TAG, "favorite_position fehlt, die Anzeige kann nicht mitlaufen");
    return;
  }
  this->favorite_pending_ = true;
  this->favorite_sent_time_ = millis();
}

void WistarCover::start_favorite_tracking_() {
  if (this->favorite_position_ == this->position)
    return;
  this->passive_start_(this->favorite_position_ > this->position ? cover::COVER_OPERATION_OPENING
                                                                 : cover::COVER_OPERATION_CLOSING,
                       this->favorite_position_);
}

void WistarCover::load_favorite_() {
  this->yaml_favorite_position_ = this->favorite_position_;
#ifdef USE_NUMBER
  if (this->favorite_number_ == nullptr || this->favorite_position_ < 0.0f)
    return;
  this->fav_pref_ = global_preferences->make_preference<StoredFavorite>(0x5A000000u | (this->address_ & 0xFFFFFF));
  StoredFavorite f{};
  if (this->fav_pref_.load(&f) && f.yaml == this->yaml_favorite_position_ && f.value >= 0.0f && f.value <= 1.0f)
    this->favorite_position_ = f.value;
  this->favorite_number_->publish_state(roundf(this->favorite_position_ * 100.0f));
#endif
}

void WistarCover::change_favorite_position(float p) {
#ifdef USE_NUMBER
  if (this->favorite_number_ == nullptr)
    return;
  this->favorite_position_ = clamp(p, 0.0f, 1.0f);
  StoredFavorite f{this->yaml_favorite_position_, this->favorite_position_};
  this->fav_pref_.save(&f);
  this->favorite_number_->publish_state(roundf(this->favorite_position_ * 100.0f));
  ESP_LOGI(TAG, "Lieblingsposition jetzt %.0f%%  adresse=0x%06X", this->favorite_position_ * 100.0f,
           static_cast<unsigned>(this->address_));
#endif
}

// --- Laufzeiten einmessen --------------------------------------------------

void WistarCover::set_status_(const std::string &text) {
  ESP_LOGI(TAG, "Einmessen: %s", text.c_str());
#ifdef USE_TEXT_SENSOR
  if (this->calibration_status_ != nullptr)
    this->calibration_status_->publish_state(text);
#endif
}

static std::string durations_text_(const char *prefix, uint32_t open, uint32_t close) {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s: auf %.1f s, zu %.1f s", prefix, open / 1000.0f, close / 1000.0f);
  return buf;
}

void WistarCover::load_durations_() {
  this->yaml_open_duration_ = this->open_duration_;
  this->yaml_close_duration_ = this->close_duration_;
  if (!this->has_durations_())
    return;
  this->dur_pref_ = global_preferences->make_preference<StoredDurations>(0x59000000u | (this->address_ & 0xFFFFFF));
  StoredDurations d{};
  if (this->dur_pref_.load(&d) && d.yaml_open == this->yaml_open_duration_ &&
      d.yaml_close == this->yaml_close_duration_ && d.open >= CALIBRATION_MIN_MS && d.open <= CALIBRATION_MAX_MS &&
      d.close >= CALIBRATION_MIN_MS && d.close <= CALIBRATION_MAX_MS) {
    this->open_duration_ = d.open;
    this->close_duration_ = d.close;
    this->set_status_(durations_text_("Gemessen", d.open, d.close));
  } else {
    this->set_status_(durations_text_("Werte aus YAML", this->open_duration_, this->close_duration_));
  }
}

void WistarCover::cancel_pending_() {
  this->favorite_pending_ = false;
  if (this->calibration_ == CALIBRATION_OFF)
    return;
  this->calibration_ = CALIBRATION_OFF;
  this->set_status_("Abgebrochen, bisherige Laufzeiten gelten weiter");
}

void WistarCover::calibrate() {
  if (!this->has_durations_()) {
    ESP_LOGW(TAG, "Einmessen braucht open_duration und close_duration");
    return;
  }
  const uint32_t now = millis();
  const uint32_t elapsed = now - this->calibration_start_;

  switch (this->calibration_) {
    case CALIBRATION_OFF:
      this->cancel_pending_();
      this->calibration_ = CALIBRATION_GO_CLOSED;
      this->target_position_ = cover::COVER_CLOSED;
      this->start_direction_(cover::COVER_OPERATION_CLOSING);
      this->set_status_("Schritt 1 von 3: drücken, sobald das Rollo ganz zu ist");
      break;

    case CALIBRATION_GO_CLOSED:
      if (elapsed < 1000)
        return;  // Doppelklick
      this->position = cover::COVER_CLOSED;
      this->calibration_ = CALIBRATION_MEASURE_OPEN;
      this->target_position_ = cover::COVER_OPEN;
      this->start_direction_(cover::COVER_OPERATION_OPENING);
      this->set_status_("Schritt 2 von 3: drücken, sobald das Rollo ganz auf ist");
      break;

    case CALIBRATION_MEASURE_OPEN:
      if (elapsed < CALIBRATION_MIN_MS)
        return;
      this->measured_open_ = elapsed;
      this->position = cover::COVER_OPEN;
      this->calibration_ = CALIBRATION_MEASURE_CLOSE;
      this->target_position_ = cover::COVER_CLOSED;
      this->start_direction_(cover::COVER_OPERATION_CLOSING);
      this->set_status_("Schritt 3 von 3: drücken, sobald das Rollo ganz zu ist");
      break;

    case CALIBRATION_MEASURE_CLOSE: {
      if (elapsed < CALIBRATION_MIN_MS)
        return;
      this->calibration_ = CALIBRATION_OFF;
      this->open_duration_ = this->measured_open_;
      this->close_duration_ = elapsed;
      this->position = cover::COVER_CLOSED;
      this->current_operation = cover::COVER_OPERATION_IDLE;
      StoredDurations d{this->yaml_open_duration_, this->yaml_close_duration_, this->open_duration_,
                        this->close_duration_};
      this->dur_pref_.save(&d);
      this->save_position_();
      global_preferences->sync();
      this->publish_state();
      this->set_status_(durations_text_("Gemessen", d.open, d.close));
      return;
    }
  }
  this->calibration_start_ = now;
}

// --- Fernbedienungen anlernen ----------------------------------------------

static std::string address_text_(uint32_t address) {
  char buf[12];
  snprintf(buf, sizeof(buf), "0x%06X", static_cast<unsigned>(address));
  return buf;
}

void WistarCover::set_remote_status_(const std::string &text) {
  ESP_LOGI(TAG, "Fernbedienungen (0x%06X): %s", static_cast<unsigned>(this->address_), text.c_str());
#ifdef USE_TEXT_SENSOR
  // Home Assistant nimmt höchstens 255 Zeichen an.
  if (this->remote_status_ != nullptr)
    this->remote_status_->publish_state(text.size() <= 255 ? text : text.substr(0, 252) + "...");
#endif
}

std::string WistarCover::known_remotes_() const {
  std::string list;
  auto add = [&list](uint32_t a) {
    if (a != 0)
      list += (list.empty() ? "" : ", ") + address_text_(a);
  };
  for (auto a : this->remote_addresses_)
    add(a);
  for (auto a : this->learned_.address)
    add(a);
  return list.empty() ? "Keine Fernbedienung bekannt" : "Bekannt: " + list;
}

void WistarCover::load_remotes_() {
  this->remotes_pref_ = global_preferences->make_preference<StoredRemotes>(0x5B000000u | (this->address_ & 0xFFFFFF));
  if (!this->remotes_pref_.load(&this->learned_))
    this->learned_ = StoredRemotes{};
  this->set_remote_status_(this->known_remotes_());
}

void WistarCover::learn_remote() {
  // Immer nur ein Rollladen lernt, sonst landet die Fernbedienung bei mehreren.
  for (auto *c : g_wistar_covers) {
    if (c != this && c->learning_) {
      c->learning_ = false;
      c->set_remote_status_(c->known_remotes_());
    }
  }
  this->learning_ = true;
  this->learn_start_ = millis();
  this->set_remote_status_("Jetzt eine Taste der Fernbedienung drücken (30 Sekunden Zeit)");
}

void WistarCover::offer_remote(uint32_t from) {
  if (!this->learning_)
    return;
  this->learning_ = false;
  if (this->has_remote_address(from)) {
    this->set_remote_status_("Schon angelernt: " + address_text_(from));
    return;
  }
  for (auto &slot : this->learned_.address) {
    if (slot != 0)
      continue;
    slot = from;
    this->remotes_pref_.save(&this->learned_);
    global_preferences->sync();
    this->set_remote_status_("Neu angelernt: " + address_text_(from));
    return;
  }
  this->set_remote_status_("Kein Platz mehr, erst angelernte Fernbedienungen löschen");
}

void WistarCover::forget_remotes() {
  this->learning_ = false;
  this->learned_ = StoredRemotes{};
  this->remotes_pref_.save(&this->learned_);
  global_preferences->sync();
  this->set_remote_status_("Angelernte gelöscht. " + this->known_remotes_());
}

// --- Empfang (RX): Spiegeln der physischen Fernbedienung -------------------

void WistarCover::passive_start_(cover::CoverOperation dir, float target) {
  // Ohne Laufzeiten: nur optimistisch auf/zu setzen.
  if (!this->has_durations_()) {
    this->position = target;
    this->current_operation = cover::COVER_OPERATION_IDLE;
    this->publish_state();
    return;
  }
  // Mit Laufzeiten: Positionsschätzung starten; loop() fährt bis zur Endlage
  // und geht dort von selbst auf IDLE (kein STOPP-Funk nötig).
  this->passive_ = true;
  this->target_position_ = target;
  this->current_operation = dir;
  this->last_recompute_time_ = millis();
  this->last_publish_time_ = millis();
  this->publish_state();
}

void WistarCover::handle_remote_stop_(uint32_t from) {
  const uint32_t now = millis();
  const bool same_press = this->stop_pressed_ && this->stop_from_ == from &&
                          (now - this->stop_last_time_) < RELEASE_GAP_MS;
  this->stop_last_time_ = now;

  if (!same_press) {
    // Neuer Tastendruck: anhalten und aktuelle Position festhalten.
    this->stop_pressed_ = true;
    this->stop_long_handled_ = false;
    this->stop_from_ = from;
    this->stop_first_time_ = now;
    this->recompute_position_();
    this->current_operation = cover::COVER_OPERATION_IDLE;
    this->save_position_();
    this->publish_state();
    ESP_LOGI(TAG, "FB STOPP  -> Sync  remote=0x%06X", static_cast<unsigned>(from));
    return;
  }

  // Wiederholung desselben Tastendrucks: nur noch auf "lang genug" prüfen.
  if (this->stop_long_handled_ || this->favorite_position_ < 0.0f ||
      (now - this->stop_first_time_) < this->favorite_hold_time_)
    return;
  this->stop_long_handled_ = true;

  ESP_LOGI(TAG, "FB STOPP lang -> gespeicherte Position %.0f%%  remote=0x%06X",
           this->favorite_position_ * 100.0f, static_cast<unsigned>(from));
  this->start_favorite_tracking_();
}

void WistarCover::apply_remote_command(uint8_t command, uint32_t from) {
  this->cancel_pending_();
  if (command != CMD_STOP)
    this->stop_pressed_ = false;
  switch (command) {
    case CMD_HAUT:
      ESP_LOGI(TAG, "FB AUF    -> Sync  remote=0x%06X",
               static_cast<unsigned>(from));
      this->passive_start_(cover::COVER_OPERATION_OPENING, cover::COVER_OPEN);
      break;
    case CMD_BAS:
      ESP_LOGI(TAG, "FB AB     -> Sync  remote=0x%06X",
               static_cast<unsigned>(from));
      this->passive_start_(cover::COVER_OPERATION_CLOSING, cover::COVER_CLOSED);
      break;
    case CMD_STOP:
      this->handle_remote_stop_(from);
      break;
    case CMD_APPAIRAGE:
      ESP_LOGI(TAG, "FB ANLERNEN empfangen  remote=0x%06X",
               static_cast<unsigned>(from));
      break;
    default:
      break;
  }
}

// --- Globaler Empfänger-Decoder --------------------------------------------

static const char *const RX_TAG = "wistar.rx";
static std::vector<WistarRemoteListener *> g_wistar_listeners;
static std::vector<int32_t> g_rx_stream;
static uint32_t g_suppress_rx_until = 0;

static const char *cmd_name_(uint8_t c) {
  switch (c) {
    case CMD_HAUT: return "AUF";
    case CMD_STOP: return "STOPP";
    case CMD_BAS: return "AB";
    case CMD_APPAIRAGE: return "ANLERNEN";
    default: return "?";
  }
}

void wistar_register_cover(WistarCover *cover) { g_wistar_covers.push_back(cover); }

void wistar_register_listener(WistarRemoteListener *listener) { g_wistar_listeners.push_back(listener); }

void wistar_note_tx(uint32_t duration_ms) {
  uint32_t until = millis() + duration_ms + 600;  // Aussendung + Sicherheitsmarge
  if (until > g_suppress_rx_until)
    g_suppress_rx_until = until;
}

void wistar_feed_rx(const std::vector<int32_t> &pulses) {
  if (pulses.empty())
    return;

  // Rohpulse an den fortlaufenden Puffer anhängen (remote_receiver liefert das
  // Signal in Stücken, weil die Lücken > idle sind).
  g_rx_stream.insert(g_rx_stream.end(), pulses.begin(), pulses.end());
  if (g_rx_stream.size() > 1200)
    g_rx_stream.erase(g_rx_stream.begin(), g_rx_stream.begin() + (g_rx_stream.size() - 800));

  for (size_t g = 0; g < g_rx_stream.size(); g++) {
    int32_t gp = g_rx_stream[g];
    // Sync-Lücke suchen (4,06 ms nach Präambel bzw. 6,19 ms zwischen Frames).
    if (gp >= -3000 || gp <= -7000)
      continue;

    size_t last_idx = g;
    std::vector<uint8_t> hb;  // Halb-Bits nach der Lücke
    for (size_t i = g + 1; i < g_rx_stream.size(); i++) {
      int32_t p = g_rx_stream[i];
      uint8_t level = (p > 0) ? 1 : 0;
      int32_t ap = (p < 0) ? -p : p;
      int count;
      if (ap >= 150 && ap <= 590)
        count = 1;
      else if (ap > 590 && ap <= 1200)
        count = 2;  // zwei zusammengefasste gleich-lange Halb-Bits
      else
        break;  // Puls passt nicht (nächste Lücke / Pause)
      for (int c = 0; c < count; c++)
        hb.push_back(level);
      last_idx = i;
      if (hb.size() >= 130)
        break;
    }

    if (hb.size() < 129) {
      // Unvollständig: wenn danach noch Daten kommen, bis hinter die Lücke
      // verwerfen und weiter scannen; sonst auf Nachschub warten.
      if (last_idx + 1 < g_rx_stream.size()) {
        g_rx_stream.erase(g_rx_stream.begin(), g_rx_stream.begin() + g + 1);
        g = static_cast<size_t>(-1);
      }
      continue;
    }
    if (hb.size() == 129)
      hb.push_back(0);  // letztes (verschmolzenes) LOW-Halb-Bit ergänzen

    // Start-Marker: der Sender beginnt mit HIGH, LOW -> [1,0]
    if (hb[0] != 1 || hb[1] != 0)
      continue;

    uint8_t rb[8] = {0};
    bool manchester_error = false;
    for (int bit = 0; bit < 64; bit++) {
      uint8_t s1 = hb[2 + bit * 2];
      uint8_t s2 = hb[2 + bit * 2 + 1];
      uint8_t v;
      // Wistar-Polarität (wie build_timings_): [1,0] = 1-Bit, [0,1] = 0-Bit.
      if (s1 == 1 && s2 == 0)
        v = 1;
      else if (s1 == 0 && s2 == 1)
        v = 0;
      else {
        manchester_error = true;
        break;
      }
      rb[bit / 8] |= static_cast<uint8_t>(v << (7 - (bit % 8)));
    }
    if (manchester_error)
      continue;

    // Dekodieren (echtes Fernbedienungs-Format, 6-Byte-Klartext + CRC-8):
    //   rb = [k, 0x01^k, cmd^k, chan^k, serHi^k, serLo^k, rolling, k]
    //   k  = crc8({0x01, cmd, chan, serHi, serLo, rolling})   (Poly 0x07, ohne Endmaske)
    uint8_t k = rb[0];
    uint8_t header = static_cast<uint8_t>(rb[1] ^ k);
    uint8_t cmd_raw = static_cast<uint8_t>(rb[2] ^ k);
    uint8_t channel = static_cast<uint8_t>(rb[3] ^ k);
    uint8_t serial_hi = static_cast<uint8_t>(rb[4] ^ k);
    uint8_t serial_lo = static_cast<uint8_t>(rb[5] ^ k);
    uint8_t rolling = rb[6];
    uint8_t payload[6] = {header, cmd_raw, channel, serial_hi, serial_lo, rolling};
    uint8_t calc = crc8(payload, 6);

    uint8_t command = static_cast<uint8_t>(cmd_raw & 0xFE);  // Low-Bit = Umschalt-Bit
    uint16_t serial = static_cast<uint16_t>((serial_hi << 8) | serial_lo);
    uint8_t c = static_cast<uint8_t>(rolling ^ serial_lo);   // Rolling-Code-Wert (nur Info)
    uint32_t rx_addr = (static_cast<uint32_t>(channel) << 16) |
                       (static_cast<uint32_t>(serial_hi) << 8) | serial_lo;

    bool crc_ok = (calc == k) && (rb[7] == k) && (header == 0x01);
    bool cmd_ok = (command == CMD_HAUT || command == CMD_STOP ||
                   command == CMD_BAS || command == CMD_APPAIRAGE);

    // Diagnose: rohe 8 Bytes + Deutung loggen.
    ESP_LOGD(RX_TAG, "Frame %02X %02X %02X %02X %02X %02X %02X %02X | k=%02X calc=%02X CRC=%s cmd=0x%02X chan=0x%02X serial=0x%04X rxaddr=0x%06X c=%u",
             rb[0], rb[1], rb[2], rb[3], rb[4], rb[5], rb[6], rb[7],
             k, calc, crc_ok ? "OK" : "BAD", command, channel, serial,
             static_cast<unsigned>(rx_addr), c);

    if (crc_ok && cmd_ok) {
      if (millis() >= g_suppress_rx_until) {
        for (auto *cov : g_wistar_covers)
          cov->offer_remote(rx_addr);
        // Ein Kanal kann mehrere Rollläden steuern, deshalb alle passenden.
        bool known = false;
        for (auto *cov : g_wistar_covers) {
          if (!cov->has_remote_address(rx_addr))
            continue;
          known = true;
          ESP_LOGI(RX_TAG, "FB-Befehl %s von 0x%06X -> Cover spiegeln",
                   cmd_name_(command), static_cast<unsigned>(rx_addr));
          cov->apply_remote_command(command, rx_addr);
        }
        for (auto *l : g_wistar_listeners)
          known |= l->on_remote_frame(command, rx_addr);
        if (!known) {
          ESP_LOGW(RX_TAG, "Unbekannte FB -> rxaddr: 0x%06X | Taste: %s",
                   static_cast<unsigned>(rx_addr), cmd_name_(command));
          ESP_LOGW(RX_TAG, ">>> Beim passenden cover 'remote_address: 0x%06X' eintragen oder per wistar.learn_remote anlernen.",
                   static_cast<unsigned>(rx_addr));
        }
      }
      // Verarbeitete Pulse bis hinter dieses Frame verwerfen.
      size_t cut = (last_idx + 1 < g_rx_stream.size()) ? (last_idx + 1) : g_rx_stream.size();
      g_rx_stream.erase(g_rx_stream.begin(), g_rx_stream.begin() + cut);
      g = static_cast<size_t>(-1);
      continue;
    }
  }
}

void WistarCover::dump_config() {
  ESP_LOGCONFIG(TAG, "Wistar Cover '%s': adresse=0x%06X, Position=%s", this->get_name().c_str(),
                static_cast<unsigned>(this->address_), this->has_durations_() ? "zeitbasiert" : "optimistisch");
}

}  // namespace wistar
}  // namespace esphome
