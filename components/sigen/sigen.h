#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <array>
#include <atomic>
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

  void add_register_sensor(uint16_t address, uint8_t type, float scale, sensor::Sensor *s) {
    this->register_sensors_.push_back({address, type, scale, s});
  }
  void set_total_pv_power_sensor(sensor::Sensor *s) { this->total_pv_power_sensor_ = s; }
  void set_battery_power_sensor(sensor::Sensor *s) { this->battery_power_sensor_ = s; }
#ifdef USE_BINARY_SENSOR
  void set_connected_sensor(binary_sensor::BinarySensor *s) { this->connected_sensor_ = s; }
#endif

  // Callable from YAML lambdas
  void request_rescan() { this->rescan_requested_.store(true); }
  std::string get_target() const;

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

 protected:
  static constexpr uint16_t REG_BASE = 30000;
  static constexpr size_t REG_SPAN = 300;
  static constexpr size_t NUM_RANGES = 7;
  static constexpr uint32_t RECONNECT_DELAY_MS = 5000;
  static constexpr uint32_t SCAN_RETRY_DELAY_MS = 60000;
  static constexpr uint32_t SCAN_CONNECT_WINDOW_MS = 400;
  static constexpr uint8_t MAX_CONNECT_FAILURES = 3;

  enum class ReadResult : uint8_t { OK, EXCEPTION, IO_ERROR };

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
  ReadResult read_registers_(uint16_t start, uint16_t count, uint16_t *out, uint8_t &exception_code);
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
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *connected_sensor_{nullptr};
#endif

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
