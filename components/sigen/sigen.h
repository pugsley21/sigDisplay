#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <array>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

namespace esphome {
namespace sigen {

enum RegType : uint8_t {
  REG_U16 = 0,
  REG_S16 = 1,
  REG_U32 = 2,
  REG_S32 = 3,
  REG_U64 = 4,
};

// Combined state of any Sigenergy EV chargers (AC EVAC and/or DC charger module)
enum EvState : uint8_t {
  EV_NONE = 0,         // no charger found
  EV_UNPLUGGED = 1,
  EV_PLUGGED = 2,      // car connected, not charging
  EV_CHARGING = 3,
  EV_DISCHARGING = 4,  // DC charger sending energy from the car (V2H / V2G)
  EV_FAULT = 5,
  EV_UNAVAILABLE = 6,
};

struct RegisterSensor {
  uint16_t address;
  uint8_t type;
  float scale;
  sensor::Sensor *sensor;
};

class SigenHub : public Component {
 public:
  void set_host(const std::string &host) { this->host_ = host; }
  void set_port(uint16_t port) { this->port_ = port; }
  void set_unit_id(uint8_t unit_id) { this->unit_id_ = unit_id; }
  void set_poll_interval(uint32_t ms) { this->poll_interval_ms_ = ms; }
  // ESPHome's register_component() calls this automatically when update_interval is in the config
  void set_update_interval(uint32_t ms) { this->poll_interval_ms_ = ms; }
  void set_io_timeout(uint32_t ms) { this->io_timeout_ms_ = ms; }
  void set_function_code(uint8_t fc) { this->function_code_ = fc; }
  void set_ev_discovery(bool enabled) { this->ev_discovery_ = enabled; }
  void set_ac_charger_unit(uint8_t unit) { this->ac_unit_cfg_ = unit; }
  void set_dc_charger_unit(uint8_t unit) { this->dc_unit_cfg_ = unit; }

  void add_register_sensor(uint16_t address, uint8_t type, float scale, sensor::Sensor *s) {
    this->register_sensors_.push_back({address, type, scale, s});
  }
  void set_total_pv_power_sensor(sensor::Sensor *s) { this->total_pv_power_sensor_ = s; }
  void set_battery_power_sensor(sensor::Sensor *s) { this->battery_power_sensor_ = s; }
  void set_home_power_sensor(sensor::Sensor *s) { this->home_power_sensor_ = s; }
  void set_ev_power_sensor(sensor::Sensor *s) { this->ev_power_sensor_ = s; }
  void set_battery_temperature_sensor(sensor::Sensor *s) { this->battery_temp_sensor_ = s; }
  void set_inverter_temperature_sensor(sensor::Sensor *s) { this->inverter_temp_sensor_ = s; }
  void set_ev_vehicle_soc_sensor(sensor::Sensor *s) { this->ev_soc_sensor_ = s; }
  void set_ev_session_energy_sensor(sensor::Sensor *s) { this->ev_session_sensor_ = s; }
  void set_ev_total_energy_sensor(sensor::Sensor *s) { this->ev_total_sensor_ = s; }
#ifdef USE_BINARY_SENSOR
  void set_connected_sensor(binary_sensor::BinarySensor *s) { this->connected_sensor_ = s; }
  void set_ev_charger_found_sensor(binary_sensor::BinarySensor *s) { this->ev_found_sensor_ = s; }
  void set_ev_plugged_in_sensor(binary_sensor::BinarySensor *s) { this->ev_plugged_sensor_ = s; }
#endif
#ifdef USE_TEXT_SENSOR
  void set_ev_status_sensor(text_sensor::TextSensor *s) { this->ev_status_sensor_ = s; }
  void set_ev_charger_type_sensor(text_sensor::TextSensor *s) { this->ev_type_sensor_ = s; }
#endif

  // Callable from YAML lambdas
  void request_rescan() { this->rescan_requested_.store(true); }
  std::string get_target() const;

  // EV charger readings for the display (main loop only). Power in W, positive = into the car.
  bool has_ev_charger() const { return this->ev_found_; }
  EvState get_ev_state() const { return this->ev_state_; }
  float get_ev_power() const { return this->ev_power_; }
  float get_ev_vehicle_soc() const { return this->ev_soc_; }
  static const char *ev_state_text(EvState st);

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

 protected:
  static constexpr uint16_t REG_BASE = 30000;
  static constexpr size_t REG_SPAN = 300;
  static constexpr size_t NUM_RANGES = 8;
  static constexpr uint32_t RECONNECT_DELAY_MS = 5000;
  static constexpr uint32_t SCAN_RETRY_DELAY_MS = 60000;
  static constexpr uint32_t SCAN_CONNECT_WINDOW_MS = 400;
  static constexpr uint8_t MAX_CONNECT_FAILURES = 3;

  // EV charger register blocks
  static constexpr uint16_t AC_BASE = 32000;  // AC charger (own device ID)
  static constexpr size_t AC_SPAN = 15;       // 32000-32014
  static constexpr uint16_t DC_BASE = 31500;  // DC charger (on its inverter's device ID)
  static constexpr size_t DC_SPAN = 23;       // 31500-31522
  static constexpr uint8_t MAX_DEVICE_ID = 16;
  static constexpr uint32_t EV_BACKOFF_MS = 60000;
  static constexpr uint32_t EV_HOLD_MS = 120000;

  enum class ReadResult : uint8_t { OK, EXCEPTION, IO_ERROR };

  struct EvRegs {
    std::array<uint16_t, AC_SPAN> ac{};
    std::array<uint16_t, DC_SPAN> dc{};
    bool ac_ok{false};
    bool dc_ok{false};
    uint8_t ac_unit{0};
    uint8_t dc_unit{0};
    // First inverter found (temperatures)
    uint8_t inv_unit{0};
    int16_t inv_temp{0};
    int16_t inv_cell{0};
    bool inv_temp_ok{false};
    bool inv_cell_ok{false};
  };

  static void task_entry_(void *param);
  void run_task_();
  bool ensure_connected_();
  bool connect_host_();
  bool connect_ip_(uint32_t ip);
  bool open_socket_(uint32_t ip, uint32_t timeout_ms, int &fd);
  uint32_t scan_subnet_();
  bool probe_(uint32_t ip);
  void disconnect_();
  bool send_all_(const uint8_t *data, size_t len);
  bool recv_all_(uint8_t *data, size_t len);
  ReadResult read_registers_(uint16_t start, uint16_t count, uint16_t *out, uint8_t &exception_code) {
    return this->read_unit_(this->unit_id_, start, count, out, exception_code);
  }
  ReadResult read_unit_(uint8_t unit, uint16_t start, uint16_t count, uint16_t *out, uint8_t &exception_code);
  bool reconnect_();
  ReadResult probe_unit_(uint8_t unit, uint16_t address);
  void discover_chargers_();
  bool poll_chargers_();
  void poll_inverter_();
  void publish_ev_();
  void set_link_state_(bool connected);
  bool get_value_(uint16_t address, uint8_t type, double &out) const;
  void publish_all_();
  static void ip_to_str_(uint32_t ip, char *buf, size_t len);

  std::string host_;
  uint16_t port_{502};
  uint8_t unit_id_{247};
  uint32_t poll_interval_ms_{2000};
  uint32_t io_timeout_ms_{2000};
  uint8_t function_code_{4};

  std::vector<RegisterSensor> register_sensors_;
  sensor::Sensor *total_pv_power_sensor_{nullptr};
  sensor::Sensor *battery_power_sensor_{nullptr};
  sensor::Sensor *home_power_sensor_{nullptr};
  sensor::Sensor *ev_power_sensor_{nullptr};
  sensor::Sensor *battery_temp_sensor_{nullptr};
  sensor::Sensor *inverter_temp_sensor_{nullptr};
  sensor::Sensor *ev_soc_sensor_{nullptr};
  sensor::Sensor *ev_session_sensor_{nullptr};
  sensor::Sensor *ev_total_sensor_{nullptr};
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *connected_sensor_{nullptr};
  binary_sensor::BinarySensor *ev_found_sensor_{nullptr};
  binary_sensor::BinarySensor *ev_plugged_sensor_{nullptr};
#endif
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *ev_status_sensor_{nullptr};
  text_sensor::TextSensor *ev_type_sensor_{nullptr};
#endif

  // EV charger configuration and discovery (polling task)
  bool ev_discovery_{true};
  uint8_t ac_unit_cfg_{0};
  uint8_t dc_unit_cfg_{0};
  bool ev_scan_needed_{true};
  uint8_t ev_failures_{0};
  uint32_t ev_retry_at_{0};
  uint32_t inv_next_ms_{0};
  EvRegs ev_work_;
  // Shared copy (lock_) and main-loop copy
  EvRegs ev_shared_;
  EvRegs ev_pub_;
  bool ev_new_{false};

  // Derived EV values (main loop)
  bool ev_found_{false};
  EvState ev_state_{EV_NONE};
  float ev_power_{NAN};
  float ev_soc_{NAN};
  float ev_ac_power_{0};
  float ev_dc_power_{0};
  bool ev_published_once_{false};
  uint32_t ev_log_ms_{0};
  float ev_ac_hold_{0};
  float ev_dc_hold_{0};
  uint32_t ev_ac_hold_ms_{0};
  uint32_t ev_dc_hold_ms_{0};

  // Discovery state (host byte order IP; 0 = unknown)
  std::atomic<uint32_t> target_ip_{0};
  std::atomic<bool> rescan_requested_{false};
  std::atomic<bool> save_pending_{false};
  std::atomic<bool> searching_{false};
  ESPPreferenceObject pref_;

  // Owned by the polling task
  int sock_{-1};
  uint16_t transaction_id_{0};
  uint8_t connect_failures_{0};
  std::array<bool, NUM_RANGES> range_unsupported_{};
  std::array<uint16_t, REG_SPAN> work_regs_{};
  std::array<bool, REG_SPAN> work_have_{};

  // Shared between the polling task and the main loop, guarded by lock_
  SemaphoreHandle_t lock_{nullptr};
  std::array<uint16_t, REG_SPAN> shared_regs_{};
  std::array<bool, REG_SPAN> shared_have_{};
  bool new_data_{false};
  bool link_up_{false};
  bool link_changed_{true};

  // Owned by the main loop
  std::array<uint16_t, REG_SPAN> pub_regs_{};
  std::array<bool, REG_SPAN> pub_have_{};

  TaskHandle_t task_handle_{nullptr};
};

}  // namespace sigen
}  // namespace esphome
