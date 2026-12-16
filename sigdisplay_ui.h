#pragma once
// sigDisplay UI helpers: theme palette, energy history, bar charts and battery time estimates.
// Included from sigdisplay.yaml via esphome: includes:

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/time.h"
#include <lvgl.h>

namespace sigui {

using esphome::ESPTime;

static const char *const UI_TAG = "sigui";

// ------------------------------------------------------------------------------------------------
// Theme palette
// ------------------------------------------------------------------------------------------------
struct Palette {
  uint32_t bg, bar, node_bg, line, junc, caption, text, clock, status;
  uint32_t solar, grid, home, batt, export_c, charge, ghost, brand, ev;
};

// Single-cell LiPo voltage (under the display's light load) to an approximate percentage.
// Below 2.5 V means no battery on the sense line: returns NAN so the icon hides.
inline float lipo_percent(float v) {
  if (std::isnan(v) || v < 2.5f)
    return NAN;
  static const float vt[11] = {3.30f, 3.60f, 3.69f, 3.74f, 3.77f, 3.80f, 3.84f, 3.89f, 3.95f, 4.03f, 4.15f};
  if (v <= vt[0])
    return 0.0f;
  if (v >= vt[10])
    return 100.0f;
  for (int i = 1; i < 11; i++) {
    if (v < vt[i])
      return 10.0f * ((i - 1) + (v - vt[i - 1]) / (vt[i] - vt[i - 1]));
  }
  return 100.0f;
}

inline Palette palette(bool dark) {
  Palette p;
  if (dark) {
    p = {0x000000, 0x111111, 0x111111, 0x303030, 0x505050, 0x808080, 0xE0E0E0, 0xBDBDBD, 0xFFB000,
         0xFFC107, 0x42A5F5, 0xE0E0E0, 0x66BB6A, 0x90CAF9, 0xA5D6A7, 0x3A3A3A, 0xFFB000, 0xBA68C8};
  } else {
    p = {0xF2F2F2, 0xDDDDDD, 0xFFFFFF, 0xC4C4C4, 0x9E9E9E, 0x616161, 0x212121, 0x424242, 0xE65100,
         0xF29900, 0x1E88E5, 0x424242, 0x2E7D32, 0x64B5F6, 0x81C784, 0xCFCFCF, 0xE65100, 0x8E24AA};
  }
  return p;
}

inline void bg(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, lv_color_hex(c), LV_PART_MAIN); }
inline void fg(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, lv_color_hex(c), LV_PART_MAIN); }
inline void border(lv_obj_t *o, uint32_t c) { lv_obj_set_style_border_color(o, lv_color_hex(c), LV_PART_MAIN); }
inline void line_col(lv_obj_t *o, uint32_t c) { lv_obj_set_style_line_color(o, lv_color_hex(c), LV_PART_MAIN); }

inline float nz(float v) { return std::isnan(v) ? 0.0f : v; }

// ------------------------------------------------------------------------------------------------
// Date helpers (day keys are yyyymmdd integers)
// ------------------------------------------------------------------------------------------------
inline time_t key_to_time(int32_t key) {
  struct tm t {};
  t.tm_year = key / 10000 - 1900;
  t.tm_mon = (key / 100) % 100 - 1;
  t.tm_mday = key % 100;
  t.tm_hour = 12;  // midday avoids daylight saving edge cases
  t.tm_isdst = -1;
  return mktime(&t);
}

inline int days_between(int32_t from, int32_t to) {
  return (int) lround(difftime(key_to_time(to), key_to_time(from)) / 86400.0);
}

inline int32_t add_days(int32_t key, int n) {
  time_t t = key_to_time(key) + (time_t) n * 86400;
  struct tm tm {};
  localtime_r(&t, &tm);
  return (tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}

inline const char *weekday(int32_t key) {
  static const char *const names[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  if (key <= 0)
    return "";
  time_t t = key_to_time(key);
  struct tm tm {};
  localtime_r(&t, &tm);
  return names[tm.tm_wday % 7];
}

// ------------------------------------------------------------------------------------------------
// Energy history, built from the display's own readings (like SigBuddy).
// Power readings are integrated into hourly kWh buckets for today and yesterday,
// plus daily totals for the last 7 complete days. Persisted to flash every 15 minutes
// and at midnight.
// ------------------------------------------------------------------------------------------------
// M_EV_SOLAR/BATT/GRID split the car's charging by where the energy came from
enum Metric : uint8_t {
  M_SOLAR = 0,
  M_HOME,
  M_IMPORT,
  M_EXPORT,
  M_CHARGE,
  M_DISCHARGE,
  M_EV,
  M_EV_SOLAR,
  M_EV_BATT,
  M_EV_GRID,
  M_COUNT
};
enum WeekField : uint8_t { W_SOLAR = 0, W_HOME, W_IMPORT, W_EXPORT, W_EV, W_COUNT };

static constexpr uint32_t HIST_VERSION = 4;
static constexpr uint8_t SOC_NONE = 255;

struct HistoryData {
  uint32_t version;
  int32_t day_key;
  float today[M_COUNT][24];
  float yesterday[M_COUNT][24];
  uint8_t soc_hour[24];
  float soc_min;
  float soc_max;
  int16_t soc_min_minute;
  int16_t soc_max_minute;
  float week[7][W_COUNT];  // index 6 = most recent complete day
  int32_t week_key[7];
};

// Earlier layouts, kept so existing history carries over on upgrade:
// v2 = v1.0.0 (6 metrics, 4 week fields), v3 = v1.1.0-beta.1 (7 metrics, 5 week fields)
template<int NM, int NW> struct HistoryLayout {
  uint32_t version;
  int32_t day_key;
  float today[NM][24];
  float yesterday[NM][24];
  uint8_t soc_hour[24];
  float soc_min;
  float soc_max;
  int16_t soc_min_minute;
  int16_t soc_max_minute;
  float week[7][NW];
  int32_t week_key[7];
};
using HistoryDataV2 = HistoryLayout<6, 4>;
using HistoryDataV3 = HistoryLayout<7, 5>;

class History {
 public:
  void begin() {
    this->pref_ =
        esphome::global_preferences->make_preference<HistoryData>(esphome::fnv1_hash("sigdisplay_history_v4"));
    if (!this->pref_.load(&this->d_) || this->d_.version != HIST_VERSION) {
      if (this->migrate_<7, 5>("sigdisplay_history_v3", 3) || this->migrate_<6, 4>("sigdisplay_history", 2)) {
        ESP_LOGI(UI_TAG, "History carried over from the previous version (day %d)", (int) this->d_.day_key);
        this->save_(true);
      } else {
        this->reset();
        ESP_LOGI(UI_TAG, "History: starting fresh");
      }
    } else {
      ESP_LOGI(UI_TAG, "History restored (day %d)", (int) this->d_.day_key);
    }
    this->ready_ = true;
  }

  void reset() {
    memset(&this->d_, 0, sizeof(this->d_));
    this->d_.version = HIST_VERSION;
    this->clear_today_();
    for (int i = 0; i < 7; i++) {
      for (int f = 0; f < W_COUNT; f++)
        this->d_.week[i][f] = NAN;
      this->d_.week_key[i] = 0;
    }
    this->last_ms_ = 0;
    this->save_(true);
  }

  // Call on every new reading (about every 2 s). Powers in W, battery positive = charging,
  // grid positive = importing.
  // ev_w is the EV charger (positive = into the car), NAN when there is no charger.
  void sample(const ESPTime &now, float solar_w, float grid_w, float batt_w, float home_w, float soc,
              float ev_w = NAN) {
    if (!this->ready_ || !now.is_valid())
      return;

    const int32_t key = now.year * 10000 + now.month * 100 + now.day_of_month;
    if (this->d_.day_key == 0)
      this->d_.day_key = key;
    if (key != this->d_.day_key)
      this->rollover_(key);

    const int h = now.hour;

    if (!std::isnan(soc)) {
      const float s = std::min(std::max(soc, 0.0f), 100.0f);
      this->d_.soc_hour[h] = (uint8_t) lroundf(s);
      const int16_t minute = (int16_t) (h * 60 + now.minute);
      if (std::isnan(this->d_.soc_min) || s < this->d_.soc_min) {
        this->d_.soc_min = s;
        this->d_.soc_min_minute = minute;
      }
      if (std::isnan(this->d_.soc_max) || s > this->d_.soc_max) {
        this->d_.soc_max = s;
        this->d_.soc_max_minute = minute;
      }
    }

    const uint32_t ms = esphome::millis();
    const uint32_t prev = this->last_ms_;
    this->last_ms_ = ms;
    if (prev == 0)
      return;
    const uint32_t dt_ms = ms - prev;
    if (dt_ms > 30000)
      return;  // gap in readings: do not invent energy

    const float k = (float) dt_ms / 3.6e9f;  // W x ms -> kWh
    auto pos = [](float v) { return (std::isnan(v) || v < 0.0f) ? 0.0f : v; };
    this->d_.today[M_SOLAR][h] += pos(solar_w) * k;
    this->d_.today[M_HOME][h] += pos(home_w) * k;
    this->d_.today[M_IMPORT][h] += pos(grid_w) * k;
    this->d_.today[M_EXPORT][h] += pos(-grid_w) * k;
    this->d_.today[M_CHARGE][h] += pos(batt_w) * k;
    this->d_.today[M_DISCHARGE][h] += pos(-batt_w) * k;
    this->d_.today[M_EV][h] += pos(ev_w) * k;
    // Where the car's energy came from, in the same mix as everything else using power right now:
    // solar not exported or stored, battery discharge, grid import
    if (pos(ev_w) > 0) {
      const float s_use = pos(pos(solar_w) - pos(-grid_w) - pos(batt_w));
      const float b_use = pos(-batt_w);
      const float g_use = pos(grid_w);
      const float total = s_use + b_use + g_use;
      const float e = pos(ev_w) * k;
      if (total > 1.0f) {
        this->d_.today[M_EV_SOLAR][h] += e * s_use / total;
        this->d_.today[M_EV_BATT][h] += e * b_use / total;
        this->d_.today[M_EV_GRID][h] += e * g_use / total;
      } else {
        this->d_.today[M_EV_GRID][h] += e;
      }
    }

    if (ms - this->last_save_ms_ > 15UL * 60UL * 1000UL)
      this->save_(false);
  }

  const HistoryData &data() const { return this->d_; }

  float today_total(int m) const {
    float t = 0;
    for (int h = 0; h < 24; h++)
      t += this->d_.today[m][h];
    return t;
  }

  float yesterday_total(int m) const {
    float t = 0;
    for (int h = 0; h < 24; h++)
      t += this->d_.yesterday[m][h];
    return t;
  }

  // Yesterday's total up to the same time of day
  float yesterday_until(int m, const ESPTime &now) const {
    float t = 0;
    for (int h = 0; h < now.hour && h < 24; h++)
      t += this->d_.yesterday[m][h];
    if (now.hour < 24)
      t += this->d_.yesterday[m][now.hour] * (now.minute / 60.0f);
    return t;
  }

 protected:
  template<int NM, int NW> bool migrate_(const char *key, uint32_t version) {
    using Old = HistoryLayout<NM, NW>;
    auto old_pref = esphome::global_preferences->make_preference<Old>(esphome::fnv1_hash(key));
    static Old old;  // static: too big for the stack
    if (!old_pref.load(&old) || old.version != version)
      return false;
    memset(&this->d_, 0, sizeof(this->d_));
    this->d_.version = HIST_VERSION;
    this->d_.day_key = old.day_key;
    for (int m = 0; m < NM && m < M_COUNT; m++) {
      memcpy(this->d_.today[m], old.today[m], sizeof(old.today[m]));
      memcpy(this->d_.yesterday[m], old.yesterday[m], sizeof(old.yesterday[m]));
    }
    // Car charging recorded before the split counts as "source unknown": put it under grid
    if constexpr (NM > M_EV) {
      for (int h = 0; h < 24; h++) {
        this->d_.today[M_EV_GRID][h] = old.today[M_EV][h];
        this->d_.yesterday[M_EV_GRID][h] = old.yesterday[M_EV][h];
      }
    }
    memcpy(this->d_.soc_hour, old.soc_hour, sizeof(old.soc_hour));
    this->d_.soc_min = old.soc_min;
    this->d_.soc_max = old.soc_max;
    this->d_.soc_min_minute = old.soc_min_minute;
    this->d_.soc_max_minute = old.soc_max_minute;
    for (int i = 0; i < 7; i++) {
      for (int f = 0; f < W_COUNT; f++) {
        if (f < NW)
          this->d_.week[i][f] = old.week[i][f];
        else  // fields that did not exist: zero on days with data, no data otherwise
          this->d_.week[i][f] = std::isnan(old.week[i][W_SOLAR]) ? NAN : 0.0f;
      }
      this->d_.week_key[i] = old.week_key[i];
    }
    return true;
  }

  void clear_today_() {
    memset(this->d_.today, 0, sizeof(this->d_.today));
    memset(this->d_.soc_hour, SOC_NONE, sizeof(this->d_.soc_hour));
    this->d_.soc_min = NAN;
    this->d_.soc_max = NAN;
    this->d_.soc_min_minute = -1;
    this->d_.soc_max_minute = -1;
  }

  void push_week_(int32_t key, const float *totals) {
    for (int i = 0; i < 6; i++) {
      memcpy(this->d_.week[i], this->d_.week[i + 1], sizeof(this->d_.week[i]));
      this->d_.week_key[i] = this->d_.week_key[i + 1];
    }
    memcpy(this->d_.week[6], totals, sizeof(this->d_.week[6]));
    this->d_.week_key[6] = key;
  }

  void rollover_(int32_t key) {
    const int gap = days_between(this->d_.day_key, key);
    const float totals[W_COUNT] = {this->today_total(M_SOLAR), this->today_total(M_HOME),
                                   this->today_total(M_IMPORT), this->today_total(M_EXPORT),
                                   this->today_total(M_EV)};
    this->push_week_(this->d_.day_key, totals);
    // Whole days with the display off show as no data
    const float none[W_COUNT] = {NAN, NAN, NAN, NAN, NAN};
    for (int i = 1; i < gap && i <= 7; i++)
      this->push_week_(add_days(this->d_.day_key, i), none);

    if (gap == 1) {
      memcpy(this->d_.yesterday, this->d_.today, sizeof(this->d_.yesterday));
    } else {
      memset(this->d_.yesterday, 0, sizeof(this->d_.yesterday));
    }
    this->clear_today_();
    ESP_LOGI(UI_TAG, "New day %d (previous %d)", (int) key, (int) this->d_.day_key);
    this->d_.day_key = key;
    this->save_(true);
  }

  void save_(bool sync) {
    this->pref_.save(&this->d_);
    if (sync)
      esphome::global_preferences->sync();
    this->last_save_ms_ = esphome::millis();
  }

  HistoryData d_{};
  esphome::ESPPreferenceObject pref_;
  bool ready_{false};
  uint32_t last_ms_{0};
  uint32_t last_save_ms_{0};
};

// ------------------------------------------------------------------------------------------------
// Simple bar charts built from plain LVGL objects.
// n columns, k series per column. Series marked "down" stack below the baseline,
// the others stack above it.
// ------------------------------------------------------------------------------------------------
class Bars {
 public:
  void create(lv_obj_t *parent, int w, int h, int n, int k, const bool *down, float base_frac,
              float bar_frac = 0.7f, float bar_offset = 0.15f, bool baseline = true) {
    if (this->created_)
      return;
    this->w_ = w;
    this->h_ = h;
    this->n_ = n;
    this->k_ = k;
    this->base_frac_ = base_frac;
    this->bar_frac_ = bar_frac;
    this->bar_off_ = bar_offset;
    this->down_.assign(down, down + k);

    if (baseline) {
      this->baseline_ = make_rect_(parent);
      const int by = std::min(h - 1, (int) lroundf(h * base_frac));
      lv_obj_set_pos(this->baseline_, 0, by);
      lv_obj_set_size(this->baseline_, w, 1);
      lv_obj_remove_flag(this->baseline_, LV_OBJ_FLAG_HIDDEN);
    }

    this->segs_.resize(n * k);
    for (auto &o : this->segs_)
      o = make_rect_(parent);
    this->created_ = true;
  }

  // Change the chart height (the parent object is resized by the caller)
  void set_height(int h) {
    if (!this->created_ || h == this->h_)
      return;
    this->h_ = h;
    if (this->baseline_ != nullptr)
      lv_obj_set_y(this->baseline_, std::min(h - 1, (int) lroundf(h * this->base_frac_)));
  }

  void set_colors(const uint32_t *cols, uint32_t axis) {
    if (!this->created_)
      return;
    for (int i = 0; i < this->n_; i++)
      for (int s = 0; s < this->k_; s++)
        bg(this->segs_[i * this->k_ + s], cols[s]);
    if (this->baseline_ != nullptr)
      bg(this->baseline_, axis);
  }

  // vals[i * k + s], all >= 0
  void set_values(const float *vals, float max_up, float max_down) {
    if (!this->created_)
      return;
    const float up_px = this->h_ * this->base_frac_;
    const float down_px = this->h_ - up_px;
    const int base_y = (int) lroundf(up_px);
    const float col_w = (float) this->w_ / this->n_;
    const int bw = std::max(1, (int) lroundf(col_w * this->bar_frac_));

    for (int i = 0; i < this->n_; i++) {
      const int bx = (int) lroundf(col_w * i + col_w * this->bar_off_);
      float up_acc = 0, down_acc = 0;
      for (int s = 0; s < this->k_; s++) {
        lv_obj_t *o = this->segs_[i * this->k_ + s];
        const float v = vals[i * this->k_ + s];
        const bool down = this->down_[s];
        const float scale_max = down ? max_down : max_up;
        const float span = down ? down_px : up_px;
        if (!(v > 0) || !(scale_max > 0) || span <= 0) {
          hide_(o);
          continue;
        }
        const float hpx = std::min(v / scale_max, 1.0f) * span;
        const float start = down ? down_acc : up_acc;
        const int a = (int) lroundf(start);
        const int b = (int) lroundf(start + hpx);
        if (down)
          down_acc += hpx;
        else
          up_acc += hpx;
        if (b - a < 1) {
          hide_(o);
          continue;
        }
        const int y = down ? base_y + a : base_y - b;
        lv_obj_set_pos(o, bx, y);
        lv_obj_set_size(o, bw, b - a);
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
          lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
      }
    }
  }

  bool created() const { return this->created_; }

 protected:
  static lv_obj_t *make_rect_(lv_obj_t *parent) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
  }

  static void hide_(lv_obj_t *o) {
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
      lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }

  bool created_{false};
  int w_{0}, h_{0}, n_{0}, k_{0};
  float base_frac_{1.0f}, bar_frac_{0.7f}, bar_off_{0.15f};
  std::vector<bool> down_;
  std::vector<lv_obj_t *> segs_;
  lv_obj_t *baseline_{nullptr};
};

// ------------------------------------------------------------------------------------------------
// Rolling 5 minute averages for the battery time estimate (samples every ~2 s)
// ------------------------------------------------------------------------------------------------
class RollingAvg {
 public:
  void add(float v) {
    if (std::isnan(v))
      return;
    this->buf_[this->idx_] = v;
    this->idx_ = (this->idx_ + 1) % N;
    if (this->count_ < N)
      this->count_++;
  }
  float avg() const {
    if (this->count_ == 0)
      return NAN;
    float s = 0;
    for (int i = 0; i < this->count_; i++)
      s += this->buf_[i];
    return s / this->count_;
  }

 protected:
  static constexpr int N = 150;
  float buf_[N]{};
  int idx_{0};
  int count_{0};
};

inline std::string fmt_duration(float hours) {
  if (std::isnan(hours) || hours < 0)
    return "";
  if (hours > 99.0f)
    return "99H+";
  const int mins = (int) lroundf(hours * 60.0f);
  char buf[16];
  if (mins >= 60)
    snprintf(buf, sizeof(buf), "%dH %02dM", mins / 60, mins % 60);
  else
    snprintf(buf, sizeof(buf), "%dM", mins);
  return buf;
}

// Time left while discharging (energy left / average house draw, as SigBuddy does),
// or time to full while charging (energy to full / average charge rate).
inline std::string battery_eta(float soc, float batt_w, float cap_kwh, float dcut, float ccut, float avg_house_w,
                               float avg_batt_w) {
  if (std::isnan(soc) || std::isnan(cap_kwh) || cap_kwh <= 0)
    return "";
  if (std::isnan(dcut))
    dcut = 0;
  if (std::isnan(ccut) || ccut <= 0)
    ccut = 100;
  if (soc >= ccut - 0.5f && !(batt_w < -50))
    return "FULL";
  if (batt_w < -50) {
    const float left = cap_kwh * std::max(soc - dcut, 0.0f) / 100.0f;
    if (!(avg_house_w > 50))
      return "";
    return fmt_duration(left / (avg_house_w / 1000.0f)) + " LEFT";
  }
  if (batt_w > 50) {
    const float need = cap_kwh * std::max(ccut - soc, 0.0f) / 100.0f;
    if (!(avg_batt_w > 50))
      return "";
    return "FULL IN " + fmt_duration(need / (avg_batt_w / 1000.0f));
  }
  return "";
}

// ------------------------------------------------------------------------------------------------
// Screen refresh helpers
// ------------------------------------------------------------------------------------------------
// Power today: up = solar, battery discharge, grid import; down = home, battery charge, export, EV.
// labels: 7 legend labels (the 7th is EV). With show_ev false the EV label is hidden and the chart
// keeps its full height.
inline void refresh_power(Bars &bars, const History &hist, lv_obj_t *const *labels, bool show_ev = false,
                          lv_obj_t *chart = nullptr, lv_obj_t *in_label = nullptr) {
  const HistoryData &d = hist.data();
  static float vals[24 * 7];
  float peak = 0.1f;
  const bool ev_used = hist.today_total(M_EV) > 0.005f;
  show_ev = show_ev || ev_used;

  // Layout: an extra legend row for EV pushes the chart down
  const int chart_y = show_ev ? 90 : 72;
  const int chart_h = show_ev ? 152 : 170;
  if (chart != nullptr && lv_obj_get_y(chart) != chart_y) {
    lv_obj_set_y(chart, chart_y);
    lv_obj_set_height(chart, chart_h);
    if (in_label != nullptr)
      lv_obj_set_y(in_label, chart_y + 2);
  }
  bars.set_height(chart_h);

  for (int i = 0; i < 24; i++) {
    float *v = &vals[i * 7];
    v[0] = d.today[M_SOLAR][i];
    v[1] = d.today[M_DISCHARGE][i];
    v[2] = d.today[M_IMPORT][i];
    v[3] = d.today[M_HOME][i];
    v[4] = d.today[M_CHARGE][i];
    v[5] = d.today[M_EXPORT][i];
    v[6] = d.today[M_EV][i];
    peak = std::max(peak, std::max(v[0] + v[1] + v[2], v[3] + v[4] + v[5] + v[6]));
  }
  bars.set_values(vals, peak, peak);

  static const char *const names[7] = {"SOLAR", "BATTERY", "GRID", "HOME", "CHARGE", "EXPORT", "EV"};
  static const int metric[7] = {M_SOLAR, M_DISCHARGE, M_IMPORT, M_HOME, M_CHARGE, M_EXPORT, M_EV};
  char buf[32];
  for (int s = 0; s < 7; s++) {
    if (labels[s] == nullptr)
      continue;
    snprintf(buf, sizeof(buf), "%s %.1f kWh", names[s], hist.today_total(metric[s]));
    lv_label_set_text(labels[s], buf);
  }
  if (labels[6] != nullptr) {
    if (show_ev)
      lv_obj_remove_flag(labels[6], LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(labels[6], LV_OBJ_FLAG_HIDDEN);
  }
}

// Car today: hour by hour charging split by source (solar, battery, grid), all above the line.
// labels: [0] solar, [1] battery, [2] grid, [3] total today, [4] solar share
inline void refresh_car(Bars &bars, const History &hist, lv_obj_t *const *labels) {
  const HistoryData &d = hist.data();
  static float vals[24 * 3];
  float peak = 0.1f;
  for (int i = 0; i < 24; i++) {
    float *v = &vals[i * 3];
    v[0] = d.today[M_EV_SOLAR][i];
    v[1] = d.today[M_EV_BATT][i];
    v[2] = d.today[M_EV_GRID][i];
    peak = std::max(peak, v[0] + v[1] + v[2]);
  }
  bars.set_values(vals, peak, peak);

  const float s = hist.today_total(M_EV_SOLAR), b = hist.today_total(M_EV_BATT), g = hist.today_total(M_EV_GRID);
  const float t = hist.today_total(M_EV);
  char buf[40];
  snprintf(buf, sizeof(buf), "SOLAR %.1f kWh", s);
  lv_label_set_text(labels[0], buf);
  snprintf(buf, sizeof(buf), "BATTERY %.1f kWh", b);
  lv_label_set_text(labels[1], buf);
  snprintf(buf, sizeof(buf), "GRID %.1f kWh", g);
  lv_label_set_text(labels[2], buf);
  snprintf(buf, sizeof(buf), "%.1f kWh", t);
  lv_label_set_text(labels[3], buf);
  if (t > 0.05f) {
    snprintf(buf, sizeof(buf), "%.0f%% SOLAR", 100.0f * s / std::max(s + b + g, 0.001f));
    lv_label_set_text(labels[4], buf);
  } else {
    lv_label_set_text(labels[4], "");
  }
}

inline void refresh_solar(Bars &today, Bars &yday, const History &hist, const ESPTime &now, lv_obj_t *l_total,
                          lv_obj_t *l_vs, lv_obj_t *l_pct) {
  const HistoryData &d = hist.data();
  float tv[24], yv[24];
  float peak = 0.1f;
  for (int i = 0; i < 24; i++) {
    tv[i] = d.today[M_SOLAR][i];
    yv[i] = d.yesterday[M_SOLAR][i];
    peak = std::max(peak, std::max(tv[i], yv[i]));
  }
  yday.set_values(yv, peak, 0);
  today.set_values(tv, peak, 0);

  char buf[48];
  const float total = hist.today_total(M_SOLAR);
  snprintf(buf, sizeof(buf), "%.1f kWh", total);
  lv_label_set_text(l_total, buf);

  const float yu = now.is_valid() ? hist.yesterday_until(M_SOLAR, now) : 0.0f;
  if (yu > 0.05f) {
    snprintf(buf, sizeof(buf), "YESTERDAY BY NOW %.1f kWh", yu);
    lv_label_set_text(l_vs, buf);
    snprintf(buf, sizeof(buf), "%+.0f%%", (total - yu) / yu * 100.0f);
    lv_label_set_text(l_pct, buf);
  } else {
    lv_label_set_text(l_vs, "NO DATA FOR YESTERDAY YET");
    lv_label_set_text(l_pct, "");
  }
}

inline void refresh_battery(Bars &bars, const History &hist, float soc_now, float ccut, lv_obj_t *l_soc,
                            lv_obj_t *l_low, lv_obj_t *l_high, lv_obj_t *l_flow) {
  const HistoryData &d = hist.data();
  float v[24];
  for (int i = 0; i < 24; i++)
    v[i] = d.soc_hour[i] == SOC_NONE ? 0.0f : (float) d.soc_hour[i];
  bars.set_values(v, 100.0f, 0);

  char buf[48];
  if (std::isnan(soc_now))
    lv_label_set_text(l_soc, "--%");
  else {
    snprintf(buf, sizeof(buf), "%.0f%%", soc_now);
    lv_label_set_text(l_soc, buf);
  }

  if (std::isnan(d.soc_min) || d.soc_min_minute < 0) {
    lv_label_set_text(l_low, "LOW --");
  } else {
    snprintf(buf, sizeof(buf), "LOW %.0f%% AT %02d:%02d", d.soc_min, d.soc_min_minute / 60, d.soc_min_minute % 60);
    lv_label_set_text(l_low, buf);
  }

  if (std::isnan(ccut) || ccut <= 0)
    ccut = 100;
  if (std::isnan(d.soc_max) || d.soc_max_minute < 0) {
    lv_label_set_text(l_high, "HIGH --");
  } else if (d.soc_max >= ccut - 0.5f) {
    snprintf(buf, sizeof(buf), "FULL AT %02d:%02d", d.soc_max_minute / 60, d.soc_max_minute % 60);
    lv_label_set_text(l_high, buf);
  } else {
    snprintf(buf, sizeof(buf), "PEAK %.0f%% AT %02d:%02d", d.soc_max, d.soc_max_minute / 60, d.soc_max_minute % 60);
    lv_label_set_text(l_high, buf);
  }

  snprintf(buf, sizeof(buf), "IN %.1f  OUT %.1f kWh", hist.today_total(M_CHARGE), hist.today_total(M_DISCHARGE));
  lv_label_set_text(l_flow, buf);
}

inline void refresh_week(Bars &solar, Bars &use, const History &hist, lv_obj_t *l_self, lv_obj_t *l_best,
                         lv_obj_t *const *day_labels) {
  const HistoryData &d = hist.data();
  float sv[7], uv[7];
  float peak = 0.1f, sum_home = 0, sum_imp = 0, best = -1;
  int best_i = -1;
  for (int i = 0; i < 7; i++) {
    const bool valid = d.week_key[i] != 0 && !std::isnan(d.week[i][W_SOLAR]);
    sv[i] = valid ? nz(d.week[i][W_SOLAR]) : 0.0f;
    uv[i] = valid ? nz(d.week[i][W_HOME]) + nz(d.week[i][W_EV]) : 0.0f;
    peak = std::max(peak, std::max(sv[i], uv[i]));
    if (valid) {
      sum_home += uv[i];
      sum_imp += nz(d.week[i][W_IMPORT]);
      if (sv[i] > best) {
        best = sv[i];
        best_i = i;
      }
    }
    lv_label_set_text(day_labels[i], d.week_key[i] == 0 ? "" : (valid ? weekday(d.week_key[i]) : "--"));
  }
  solar.set_values(sv, peak, 0);
  use.set_values(uv, peak, 0);

  char buf[48];
  if (sum_home > 0.05f) {
    const float share = std::min(std::max((1.0f - sum_imp / sum_home) * 100.0f, 0.0f), 100.0f);
    snprintf(buf, sizeof(buf), "%.0f%%", share);
    lv_label_set_text(l_self, buf);
  } else {
    lv_label_set_text(l_self, "--%");
  }

  if (best_i >= 0) {
    snprintf(buf, sizeof(buf), "BEST DAY %s %.1f kWh", weekday(d.week_key[best_i]), best);
    lv_label_set_text(l_best, buf);
  } else {
    lv_label_set_text(l_best, "BEST DAY --");
  }
}

// ------------------------------------------------------------------------------------------------
// EV charger as shown on screen: the real charger, or made-up values in demo mode
// (demo mode only changes the display, never Home Assistant or the history).
// state uses the hub's EvState numbers: 0 none, 1 unplugged, 2 plugged in, 3 charging,
// 4 discharging, 5 fault, 6 unavailable.
// ------------------------------------------------------------------------------------------------
struct EvView {
  bool show;
  int state;
  float power;  // W, positive = into the car
  float soc;    // car battery %, NAN when unknown
};

inline EvView ev_view(bool demo, bool found, int state, float power, float soc) {
  if (demo) {
    // Slowly varying 7 kW charge with the car's battery creeping up
    const float t = esphome::millis() / 1000.0f;
    const float p = 7200.0f + 150.0f * sinf(t / 7.0f);
    const float s = 42.0f + fmodf(t / 60.0f, 50.0f);
    return {true, 3, p, s};
  }
  return {found, state, power, soc};
}

inline const char *ev_caption(int state) {
  switch (state) {
    case 1:
      return "UNPLUGGED";
    case 2:
      return "PLUGGED IN";
    case 3:
      return "CHARGING";
    case 4:
      return "TO HOME";
    case 5:
      return "FAULT";
    case 6:
      return "OFFLINE";
    default:
      return "";
  }
}

// Temperature line on the live screen, e.g. "BAT 24°C". Caption colour, orange at or above hot.
inline void temp_label(lv_obj_t *l, const char *name, float t, float hot, const Palette &p) {
  if (std::isnan(t)) {
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "%s %.0f\xC2\xB0" "C", name, t);
  lv_label_set_text(l, buf);
  fg(l, t >= hot ? p.status : p.caption);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
}

// ------------------------------------------------------------------------------------------------
// WiFi change: start the setup hotspot (with a fresh random password) and its captive portal
// while the display stays connected. ESPHome only starts these itself when the WiFi network is
// lost, and keeps the functions protected, so they are reached through the standard explicit
// instantiation technique. If a future ESPHome renames them, the build stops with an error here.
// ------------------------------------------------------------------------------------------------
namespace wifi_access {
template<typename Tag, typename Tag::type M> struct Grant {
  friend typename Tag::type get(Tag) { return M; }
};
struct SetupAp {
  using type = void (esphome::wifi::WiFiComponent::*)();
  friend type get(SetupAp);
};
struct StartPortal {
  using type = void (esphome::wifi::WiFiComponent::*)();
  friend type get(StartPortal);
};
template struct Grant<SetupAp, &esphome::wifi::WiFiComponent::setup_ap_config_>;
template struct Grant<StartPortal, &esphome::wifi::WiFiComponent::start_ap_portal_>;
}  // namespace wifi_access

static constexpr const char *SETUP_SSID = "sigDisplay Setup";

struct WifiSetup {
  bool active{false};
  bool saw_disconnect{false};
  uint32_t started_ms{0};
  char password[9]{};
  std::string start_ssid;
};
inline WifiSetup wifi_setup;

// Returns the QR text for joining the hotspot
inline std::string start_wifi_setup(const std::string &current_ssid) {
  auto *w = esphome::wifi::global_wifi_component;
  WifiSetup &ws = wifi_setup;
  if (!ws.active) {
    snprintf(ws.password, sizeof(ws.password), "%08u", (unsigned) (esphome::random_uint32() % 100000000u));
    esphome::wifi::WiFiAP ap;
    ap.set_ssid(SETUP_SSID);
    ap.set_password(ws.password);
    w->set_ap(ap);
    (w->*get(wifi_access::SetupAp{}))();
    (w->*get(wifi_access::StartPortal{}))();
    ws.active = true;
    ws.saw_disconnect = false;
    ws.started_ms = esphome::millis();
    ws.start_ssid = current_ssid;
    ESP_LOGI(UI_TAG, "WiFi setup hotspot '%s' started", SETUP_SSID);
  }
  return std::string("WIFI:T:WPA;S:") + SETUP_SSID + ";P:" + ws.password + ";;";
}

// ------------------------------------------------------------------------------------------------
// Global UI state
// ------------------------------------------------------------------------------------------------
// Set once ui_init has built the screens. Theme and chart updates do nothing before then,
// because LVGL widgets do not exist yet early in boot.
inline bool ui_ready = false;
inline History history;
inline Bars power_bars;
inline Bars solar_today_bars;
inline Bars solar_yday_bars;
inline Bars soc_bars;
inline Bars week_solar_bars;
inline Bars week_use_bars;
inline RollingAvg house_avg;
inline RollingAvg batt_avg;
inline Bars car_bars;
inline bool ev_demo = false;

}  // namespace sigui
