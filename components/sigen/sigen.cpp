#include "sigen.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/components/network/util.h"

#include <esp_netif.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cmath>

namespace esphome {
namespace sigen {

static const char *const TAG = "sigen";

struct RegRange {
  uint16_t start;
  uint16_t count;
};

// Contiguous blocks of documented plant registers (unit ID 247).
// Read separately so one unsupported block on older firmware does not take out the rest.
static const RegRange RANGES[] = {
    {30000, 73},  // 30000-30072: time, EMS, grid, SOC, alarms 1-4, plant/PV/ESS power, state, ESS limits, alarm 5
    {30083, 5},   // 30083-30087: rated capacity, cut-off SOCs, SOH
    {30088, 10},  // 30088-30097: lifetime PV, consumed today, lifetime consumed
    {30194, 2},   // 30194-30195: third-party PV power
    {30200, 8},   // 30200-30207: lifetime battery charge / discharge
    {30216, 8},   // 30216-30223: lifetime grid import / export
    {30282, 4},   // 30282-30285: general load, total load
    {30286, 1},   // 30286: battery average cell temperature (newer firmware)
};

void SigenHub::ip_to_str_(uint32_t ip, char *buf, size_t len) {
  snprintf(buf, len, "%u.%u.%u.%u", (unsigned) ((ip >> 24) & 0xFF), (unsigned) ((ip >> 16) & 0xFF),
           (unsigned) ((ip >> 8) & 0xFF), (unsigned) (ip & 0xFF));
}

void SigenHub::setup() {
  static_assert(sizeof(RANGES) / sizeof(RANGES[0]) == NUM_RANGES, "NUM_RANGES mismatch");
  if (this->poll_interval_ms_ < 1000)
    this->poll_interval_ms_ = 1000;

  this->pref_ = global_preferences->make_preference<uint32_t>(fnv1_hash("sigen_target_ip"));
  if (this->host_.empty()) {
    uint32_t saved = 0;
    if (this->pref_.load(&saved) && saved != 0) {
      this->target_ip_.store(saved);
      char buf[16];
      ip_to_str_(saved, buf, sizeof(buf));
      ESP_LOGI(TAG, "Using remembered Sigenergy address %s", buf);
    }
  }

  this->lock_ = xSemaphoreCreateMutex();
  if (this->lock_ == nullptr) {
    ESP_LOGE(TAG, "Could not create mutex");
    this->mark_failed();
    return;
  }

  BaseType_t ok = xTaskCreate(SigenHub::task_entry_, "sigen_modbus", 4096, this, 1, &this->task_handle_);
  if (ok != pdPASS) {
    ESP_LOGE(TAG, "Could not start polling task");
    this->mark_failed();
  }
}

void SigenHub::dump_config() {
  ESP_LOGCONFIG(TAG, "Sigenergy Modbus TCP:");
  if (this->host_.empty()) {
    ESP_LOGCONFIG(TAG, "  Host: auto-discover (port %u)", (unsigned) this->port_);
  } else {
    ESP_LOGCONFIG(TAG, "  Host: %s:%u", this->host_.c_str(), (unsigned) this->port_);
  }
  ESP_LOGCONFIG(TAG, "  Unit ID: %u", (unsigned) this->unit_id_);
  ESP_LOGCONFIG(TAG, "  Function code: 0x%02X", (unsigned) this->function_code_);
  ESP_LOGCONFIG(TAG, "  Poll interval: %ums", (unsigned) this->poll_interval_ms_);
  ESP_LOGCONFIG(TAG, "  Register sensors: %u", (unsigned) this->register_sensors_.size());
  if (this->ac_unit_cfg_ != 0 || this->dc_unit_cfg_ != 0) {
    ESP_LOGCONFIG(TAG, "  EV chargers: AC device %u, DC device %u (0 = none)", (unsigned) this->ac_unit_cfg_,
                  (unsigned) this->dc_unit_cfg_);
  } else {
    ESP_LOGCONFIG(TAG, "  EV chargers: %s", this->ev_discovery_ ? "auto-detect" : "off");
  }
}

std::string SigenHub::get_target() const {
  if (!this->host_.empty())
    return this->host_;
  if (this->searching_.load())
    return "searching";
  const uint32_t ip = this->target_ip_.load();
  if (ip == 0)
    return "not found";
  char buf[16];
  ip_to_str_(ip, buf, sizeof(buf));
  return std::string(buf);
}

void SigenHub::task_entry_(void *param) {
  auto *self = static_cast<SigenHub *>(param);
  self->run_task_();
}

void SigenHub::set_link_state_(bool connected) {
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  if (this->link_up_ != connected) {
    this->link_up_ = connected;
    this->link_changed_ = true;
  }
  xSemaphoreGive(this->lock_);
}

bool SigenHub::ensure_connected_() {
  // A rescan request drops the current connection and forgets the address
  if (this->rescan_requested_.exchange(false)) {
    ESP_LOGI(TAG, "Search requested");
    this->disconnect_();
    this->target_ip_.store(0);
    this->connect_failures_ = 0;
    this->ev_scan_needed_ = true;
  }

  if (this->sock_ >= 0)
    return true;

  if (!this->host_.empty())
    return this->connect_host_();

  if (this->target_ip_.load() == 0) {
    this->searching_.store(true);
    const uint32_t found = this->scan_subnet_();
    this->searching_.store(false);
    if (found == 0)
      return false;
    this->target_ip_.store(found);
    this->save_pending_.store(true);
  }

  if (this->connect_ip_(this->target_ip_.load())) {
    this->connect_failures_ = 0;
    return true;
  }

  if (++this->connect_failures_ >= MAX_CONNECT_FAILURES) {
    ESP_LOGW(TAG, "Remembered address not answering, searching again");
    this->target_ip_.store(0);
    this->connect_failures_ = 0;
  }
  return false;
}

void SigenHub::run_task_() {
  uint16_t buf[125];

  while (true) {
    const uint32_t cycle_start = millis();

    if (!network::is_connected()) {
      this->disconnect_();
      this->set_link_state_(false);
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }

    if (!this->ensure_connected_()) {
      this->set_link_state_(false);
      const bool nothing_found = this->host_.empty() && this->target_ip_.load() == 0;
      vTaskDelay(pdMS_TO_TICKS(nothing_found ? SCAN_RETRY_DELAY_MS : RECONNECT_DELAY_MS));
      continue;
    }

    // Look for EV chargers once per connection (and again after a search or lost link)
    if (this->ev_scan_needed_) {
      this->ev_scan_needed_ = false;
      this->discover_chargers_();
    }

    this->work_have_.fill(false);
    bool io_ok = true;
    size_t blocks_read = 0;

    for (size_t i = 0; i < NUM_RANGES; i++) {
      if (this->range_unsupported_[i])
        continue;
      const RegRange &r = RANGES[i];
      uint8_t exc = 0;
      ReadResult res = this->read_registers_(r.start, r.count, buf, exc);

      if (res == ReadResult::OK) {
        const size_t base = r.start - REG_BASE;
        for (uint16_t j = 0; j < r.count; j++) {
          this->work_regs_[base + j] = buf[j];
          this->work_have_[base + j] = true;
        }
        blocks_read++;
      } else if (res == ReadResult::EXCEPTION) {
        if (exc == 0x02) {
          this->range_unsupported_[i] = true;
          ESP_LOGW(TAG, "Registers %u-%u not supported by this system, skipping them", (unsigned) r.start,
                   (unsigned) (r.start + r.count - 1));
        } else {
          ESP_LOGW(TAG, "Modbus exception 0x%02X reading %u (count %u)", (unsigned) exc, (unsigned) r.start,
                   (unsigned) r.count);
        }
      } else {
        io_ok = false;
        break;
      }
    }

    if (!io_ok) {
      ESP_LOGW(TAG, "Connection to %s lost, reconnecting", this->get_target().c_str());
      this->disconnect_();
      this->set_link_state_(false);
      this->ev_scan_needed_ = true;
      vTaskDelay(pdMS_TO_TICKS(RECONNECT_DELAY_MS));
      continue;
    }

    if (blocks_read > 0) {
      this->poll_chargers_();
      this->poll_inverter_();
      xSemaphoreTake(this->lock_, portMAX_DELAY);
      this->shared_regs_ = this->work_regs_;
      this->shared_have_ = this->work_have_;
      this->ev_shared_ = this->ev_work_;
      this->new_data_ = true;
      if (!this->link_up_) {
        this->link_up_ = true;
        this->link_changed_ = true;
      }
      xSemaphoreGive(this->lock_);
    } else {
      this->set_link_state_(false);
    }

    const uint32_t elapsed = millis() - cycle_start;
    if (elapsed < this->poll_interval_ms_) {
      vTaskDelay(pdMS_TO_TICKS(this->poll_interval_ms_ - elapsed));
    } else {
      vTaskDelay(1);
    }
  }
}

bool SigenHub::open_socket_(uint32_t ip, uint32_t timeout_ms, int &fd) {
  int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s < 0)
    return false;

  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_port = htons(this->port_);
  sa.sin_addr.s_addr = htonl(ip);

  // Non-blocking connect so an offline device cannot stall us for long
  int flags = ::fcntl(s, F_GETFL, 0);
  ::fcntl(s, F_SETFL, flags | O_NONBLOCK);
  int rc = ::connect(s, (struct sockaddr *) &sa, sizeof(sa));

  if (rc < 0 && errno != EINPROGRESS) {
    ::close(s);
    return false;
  }

  if (rc < 0) {
    fd_set wfds;
    FD_ZERO(&wfds);
    FD_SET(s, &wfds);
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    rc = ::select(s + 1, nullptr, &wfds, nullptr, &tv);
    if (rc <= 0) {
      ::close(s);
      return false;
    }
    int so_err = 0;
    socklen_t len = sizeof(so_err);
    ::getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &len);
    if (so_err != 0) {
      ::close(s);
      return false;
    }
  }

  // Back to blocking with send/receive timeouts
  ::fcntl(s, F_SETFL, flags);
  struct timeval tv;
  tv.tv_sec = this->io_timeout_ms_ / 1000;
  tv.tv_usec = (this->io_timeout_ms_ % 1000) * 1000;
  ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  int one = 1;
  ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

  fd = s;
  return true;
}

bool SigenHub::connect_ip_(uint32_t ip) {
  char buf[16];
  ip_to_str_(ip, buf, sizeof(buf));
  int fd = -1;
  if (!this->open_socket_(ip, this->io_timeout_ms_, fd)) {
    ESP_LOGW(TAG, "Cannot connect to %s:%u - is Modbus TCP enabled?", buf, (unsigned) this->port_);
    return false;
  }
  this->sock_ = fd;
  ESP_LOGI(TAG, "Connected to %s:%u (unit %u)", buf, (unsigned) this->port_, (unsigned) this->unit_id_);
  return true;
}

bool SigenHub::connect_host_() {
  struct addrinfo hints;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  struct addrinfo *res = nullptr;
  int err = ::getaddrinfo(this->host_.c_str(), nullptr, &hints, &res);
  if (err != 0 || res == nullptr) {
    ESP_LOGW(TAG, "Cannot resolve %s", this->host_.c_str());
    return false;
  }
  const uint32_t ip = ntohl(reinterpret_cast<struct sockaddr_in *>(res->ai_addr)->sin_addr.s_addr);
  ::freeaddrinfo(res);
  return this->connect_ip_(ip);
}

uint32_t SigenHub::scan_subnet_() {
  esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t info;
  if (netif == nullptr || esp_netif_get_ip_info(netif, &info) != ESP_OK || info.ip.addr == 0) {
    ESP_LOGW(TAG, "No IP address yet, cannot search");
    return 0;
  }

  const uint32_t own = ntohl(info.ip.addr);
  const uint32_t mask = ntohl(info.netmask.addr);
  uint32_t first = (own & mask) + 1;
  uint32_t last = ((own & mask) | ~mask) - 1;
  // Keep the scan sane on very large subnets: fall back to our own /24
  if (mask == 0 || last < first || last - first > 1022) {
    first = (own & 0xFFFFFF00u) + 1;
    last = (own & 0xFFFFFF00u) + 254;
  }

  char a[16], b[16];
  ip_to_str_(first, a, sizeof(a));
  ip_to_str_(last, b, sizeof(b));
  ESP_LOGI(TAG, "Searching %s - %s for a Sigenergy system on port %u", a, b, (unsigned) this->port_);

  static constexpr int BATCH = 4;
  uint32_t next = first;
  int empty_batches = 0;

  while (next <= last) {
    int fds[BATCH];
    uint32_t ips[BATCH];
    int n = 0;

    while (n < BATCH && next <= last) {
      const uint32_t ip = next;
      if (ip == own) {
        next++;
        continue;
      }
      int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
      if (s < 0)
        break;  // out of sockets for now, probe what we have and retry this address
      next++;
      int flags = ::fcntl(s, F_GETFL, 0);
      ::fcntl(s, F_SETFL, flags | O_NONBLOCK);
      struct sockaddr_in sa;
      memset(&sa, 0, sizeof(sa));
      sa.sin_family = AF_INET;
      sa.sin_port = htons(this->port_);
      sa.sin_addr.s_addr = htonl(ip);
      int rc = ::connect(s, (struct sockaddr *) &sa, sizeof(sa));
      if (rc == 0 || errno == EINPROGRESS) {
        fds[n] = s;
        ips[n] = ip;
        n++;
      } else {
        ::close(s);
      }
    }

    if (n == 0) {
      if (++empty_batches > 50) {
        ESP_LOGW(TAG, "Search aborted: no free sockets");
        return 0;
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    empty_batches = 0;

    // Give the batch time to complete, then check which connected
    vTaskDelay(pdMS_TO_TICKS(SCAN_CONNECT_WINDOW_MS));

    fd_set wfds;
    FD_ZERO(&wfds);
    int maxfd = -1;
    for (int i = 0; i < n; i++) {
      FD_SET(fds[i], &wfds);
      if (fds[i] > maxfd)
        maxfd = fds[i];
    }
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    ::select(maxfd + 1, nullptr, &wfds, nullptr, &tv);

    uint32_t open_ips[BATCH];
    int n_open = 0;
    for (int i = 0; i < n; i++) {
      if (FD_ISSET(fds[i], &wfds)) {
        int so_err = 0;
        socklen_t len = sizeof(so_err);
        ::getsockopt(fds[i], SOL_SOCKET, SO_ERROR, &so_err, &len);
        if (so_err == 0)
          open_ips[n_open++] = ips[i];
      }
      ::close(fds[i]);
    }

    for (int j = 0; j < n_open; j++) {
      char buf[16];
      ip_to_str_(open_ips[j], buf, sizeof(buf));
      ESP_LOGI(TAG, "Port %u open on %s, checking for Sigenergy", (unsigned) this->port_, buf);
      if (this->probe_(open_ips[j]))
        return open_ips[j];
    }
  }

  ESP_LOGW(TAG, "No Sigenergy system found on this subnet - set host: manually if it is on another network");
  return 0;
}

bool SigenHub::probe_(uint32_t ip) {
  char buf[16];
  ip_to_str_(ip, buf, sizeof(buf));

  int fd = -1;
  if (!this->open_socket_(ip, 1000, fd))
    return false;

  this->sock_ = fd;
  uint16_t val = 0;
  uint8_t exc = 0;
  ReadResult r = this->read_registers_(30051, 1, &val, exc);
  this->disconnect_();

  if (r == ReadResult::OK) {
    ESP_LOGI(TAG, "Found Sigenergy system at %s (running state %u)", buf, (unsigned) val);
    return true;
  }
  if (r == ReadResult::EXCEPTION) {
    ESP_LOGW(TAG, "%s answered with Modbus exception 0x%02X - if this is the Sigenergy, try register_type: holding",
             buf, (unsigned) exc);
  }
  return false;
}

void SigenHub::disconnect_() {
  if (this->sock_ >= 0) {
    ::close(this->sock_);
    this->sock_ = -1;
  }
}

bool SigenHub::send_all_(const uint8_t *data, size_t len) {
  size_t sent = 0;
  while (sent < len) {
    ssize_t n = ::send(this->sock_, data + sent, len - sent, 0);
    if (n <= 0)
      return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

bool SigenHub::recv_all_(uint8_t *data, size_t len) {
  size_t got = 0;
  while (got < len) {
    ssize_t n = ::recv(this->sock_, data + got, len - got, 0);
    if (n <= 0)
      return false;
    got += static_cast<size_t>(n);
  }
  return true;
}

SigenHub::ReadResult SigenHub::read_unit_(uint8_t unit, uint16_t start, uint16_t count, uint16_t *out,
                                          uint8_t &exception_code) {
  const uint16_t tid = ++this->transaction_id_;

  uint8_t req[12];
  req[0] = static_cast<uint8_t>(tid >> 8);
  req[1] = static_cast<uint8_t>(tid & 0xFF);
  req[2] = 0;  // protocol id
  req[3] = 0;
  req[4] = 0;  // length = 6
  req[5] = 6;
  req[6] = unit;
  req[7] = this->function_code_;
  req[8] = static_cast<uint8_t>(start >> 8);
  req[9] = static_cast<uint8_t>(start & 0xFF);
  req[10] = static_cast<uint8_t>(count >> 8);
  req[11] = static_cast<uint8_t>(count & 0xFF);

  if (!this->send_all_(req, sizeof(req)))
    return ReadResult::IO_ERROR;

  uint8_t hdr[7];
  if (!this->recv_all_(hdr, sizeof(hdr)))
    return ReadResult::IO_ERROR;

  const uint16_t rtid = (static_cast<uint16_t>(hdr[0]) << 8) | hdr[1];
  const uint16_t len = (static_cast<uint16_t>(hdr[4]) << 8) | hdr[5];
  if (len < 2 || len > 254)
    return ReadResult::IO_ERROR;

  uint8_t pdu[254];
  const size_t pdu_len = len - 1;  // length includes the unit id byte already read
  if (!this->recv_all_(pdu, pdu_len))
    return ReadResult::IO_ERROR;

  if (rtid != tid) {
    ESP_LOGW(TAG, "Transaction id mismatch (sent %u, got %u)", (unsigned) tid, (unsigned) rtid);
    return ReadResult::IO_ERROR;
  }

  if (pdu[0] == (this->function_code_ | 0x80)) {
    exception_code = pdu_len >= 2 ? pdu[1] : 0;
    return ReadResult::EXCEPTION;
  }

  if (pdu[0] != this->function_code_ || pdu[1] != count * 2 || pdu_len < 2u + count * 2u)
    return ReadResult::IO_ERROR;

  for (uint16_t i = 0; i < count; i++) {
    out[i] = (static_cast<uint16_t>(pdu[2 + i * 2]) << 8) | pdu[3 + i * 2];
  }
  return ReadResult::OK;
}

void SigenHub::loop() {
  if (this->lock_ == nullptr)
    return;

  // Persist a newly discovered address from the main loop (preferences are not thread-safe)
  if (this->save_pending_.exchange(false)) {
    uint32_t ip = this->target_ip_.load();
    this->pref_.save(&ip);
    global_preferences->sync();
  }

  if (xSemaphoreTake(this->lock_, 0) != pdTRUE)
    return;

  const bool have_new = this->new_data_;
  if (have_new) {
    this->pub_regs_ = this->shared_regs_;
    this->pub_have_ = this->shared_have_;
    this->ev_pub_ = this->ev_shared_;
    this->new_data_ = false;
  }
  const bool link_changed = this->link_changed_;
  const bool link_up = this->link_up_;
  this->link_changed_ = false;
  xSemaphoreGive(this->lock_);

#ifdef USE_BINARY_SENSOR
  if (link_changed && this->connected_sensor_ != nullptr)
    this->connected_sensor_->publish_state(link_up);
#else
  (void) link_changed;
  (void) link_up;
#endif

  if (have_new)
    this->publish_all_();
}

bool SigenHub::get_value_(uint16_t address, uint8_t type, double &out) const {
  if (address < REG_BASE)
    return false;
  const size_t idx = address - REG_BASE;
  size_t words = 1;
  if (type == REG_U32 || type == REG_S32)
    words = 2;
  else if (type == REG_U64)
    words = 4;
  if (idx + words > REG_SPAN)
    return false;
  for (size_t w = 0; w < words; w++) {
    if (!this->pub_have_[idx + w])
      return false;
  }

  switch (type) {
    case REG_U16:
      out = this->pub_regs_[idx];
      break;
    case REG_S16:
      out = static_cast<int16_t>(this->pub_regs_[idx]);
      break;
    case REG_U32:
      out = (static_cast<uint32_t>(this->pub_regs_[idx]) << 16) | this->pub_regs_[idx + 1];
      break;
    case REG_S32:
      out = static_cast<int32_t>((static_cast<uint32_t>(this->pub_regs_[idx]) << 16) | this->pub_regs_[idx + 1]);
      break;
    case REG_U64: {
      uint64_t v = 0;
      for (size_t w = 0; w < 4; w++)
        v = (v << 16) | this->pub_regs_[idx + w];
      out = static_cast<double>(v);
      break;
    }
    default:
      return false;
  }
  return true;
}

static inline uint32_t u32_at(const uint16_t *r) { return (static_cast<uint32_t>(r[0]) << 16) | r[1]; }
static inline int32_t s32_at(const uint16_t *r) { return static_cast<int32_t>(u32_at(r)); }

const char *SigenHub::ev_state_text(EvState st) {
  switch (st) {
    case EV_UNPLUGGED:
      return "Unplugged";
    case EV_PLUGGED:
      return "Plugged in";
    case EV_CHARGING:
      return "Charging";
    case EV_DISCHARGING:
      return "Discharging";
    case EV_FAULT:
      return "Fault";
    case EV_UNAVAILABLE:
      return "Unavailable";
    default:
      return "No charger";
  }
}

bool SigenHub::reconnect_() {
  this->disconnect_();
  if (!this->host_.empty())
    return this->connect_host_();
  const uint32_t ip = this->target_ip_.load();
  return ip != 0 && this->connect_ip_(ip);
}

// Reads one register from a device ID. A timeout leaves the stream out of step,
// so the connection is reopened before anything else is read.
SigenHub::ReadResult SigenHub::probe_unit_(uint8_t unit, uint16_t address) {
  uint16_t v = 0;
  uint8_t exc = 0;
  ReadResult r = this->read_unit_(unit, address, 1, &v, exc);
  if (r == ReadResult::IO_ERROR)
    this->reconnect_();
  return r;
}

// Same walk as the Sigenergy Modbus integration: device IDs from 1 upwards are inverters
// (some with a DC charger module) followed by AC chargers. Stop at the first ID that answers
// none of the checks.
void SigenHub::discover_chargers_() {
  uint8_t ac = this->ac_unit_cfg_;
  uint8_t dc = this->dc_unit_cfg_;
  uint8_t inv = 0;
  const bool find_chargers = this->ev_discovery_ && ac == 0 && dc == 0;

  ESP_LOGI(TAG, "Looking for inverters%s", find_chargers ? " and EV chargers" : "");
  for (uint8_t id = 1; id <= MAX_DEVICE_ID && this->sock_ >= 0; id++) {
    if (this->probe_unit_(id, DC_BASE + 1) == ReadResult::OK) {  // DC charger charging current
      ESP_LOGI(TAG, "  Device %u: inverter with DC charger", (unsigned) id);
      if (inv == 0)
        inv = id;
      if (find_chargers && dc == 0)
        dc = id;
      continue;
    }
    if (this->sock_ < 0)
      break;
    if (this->probe_unit_(id, 30578) == ReadResult::OK) {  // inverter running state
      ESP_LOGI(TAG, "  Device %u: inverter", (unsigned) id);
      if (inv == 0)
        inv = id;
      continue;
    }
    if (this->sock_ < 0)
      break;
    if (this->probe_unit_(id, AC_BASE) == ReadResult::OK) {  // AC charger system state
      ESP_LOGI(TAG, "  Device %u: AC charger", (unsigned) id);
      if (find_chargers && ac == 0)
        ac = id;
      continue;
    }
    break;
  }

  if (!this->ev_discovery_ && this->ac_unit_cfg_ == 0 && this->dc_unit_cfg_ == 0) {
    ESP_LOGI(TAG, "EV charger search is off");
  } else if (ac == 0 && dc == 0) {
    ESP_LOGI(TAG, "No EV charger found");
  } else {
    ESP_LOGI(TAG, "EV charger: AC device %u, DC device %u (0 = none)", (unsigned) ac, (unsigned) dc);
  }
  if (inv == 0)
    ESP_LOGI(TAG, "No inverter answered - inverter temperature not available");
  this->ev_work_.ac_unit = ac;
  this->ev_work_.dc_unit = dc;
  this->ev_work_.inv_unit = inv;
  this->ev_work_.ac_ok = false;
  this->ev_work_.dc_ok = false;
  this->ev_work_.inv_temp_ok = false;
  this->ev_work_.inv_cell_ok = false;
  this->ev_failures_ = 0;
  this->ev_retry_at_ = 0;
  this->inv_next_ms_ = 0;
}

// Inverter temperatures change slowly: read every 10 s
void SigenHub::poll_inverter_() {
  EvRegs &w = this->ev_work_;
  if (w.inv_unit == 0 || this->sock_ < 0)
    return;
  const uint32_t now = millis();
  if (this->inv_next_ms_ != 0 && (int32_t) (now - this->inv_next_ms_) < 0)
    return;
  this->inv_next_ms_ = now + 10000;
  if (this->inv_next_ms_ == 0)
    this->inv_next_ms_ = 1;

  uint8_t exc = 0;
  uint16_t v = 0;
  ReadResult r = this->read_unit_(w.inv_unit, 31003, 1, &v, exc);  // PCS internal temperature
  if (r == ReadResult::IO_ERROR) {
    w.inv_temp_ok = false;
    this->reconnect_();
    this->inv_next_ms_ = now + 60000;
    return;
  }
  w.inv_temp_ok = r == ReadResult::OK;
  if (w.inv_temp_ok)
    w.inv_temp = static_cast<int16_t>(v);

  r = this->read_unit_(w.inv_unit, 30603, 1, &v, exc);  // battery average cell temperature
  if (r == ReadResult::IO_ERROR) {
    w.inv_cell_ok = false;
    this->reconnect_();
    return;
  }
  w.inv_cell_ok = r == ReadResult::OK;
  if (w.inv_cell_ok)
    w.inv_cell = static_cast<int16_t>(v);
}

// Charger problems never take the plant data down: a charger that stops answering is
// retried after a minute.
bool SigenHub::poll_chargers_() {
  EvRegs &w = this->ev_work_;
  if (w.ac_unit == 0 && w.dc_unit == 0)
    return true;
  if (this->ev_retry_at_ != 0 && (int32_t) (millis() - this->ev_retry_at_) < 0)
    return true;
  this->ev_retry_at_ = 0;

  bool io_ok = true;
  uint8_t exc = 0;
  if (w.ac_unit != 0 && this->sock_ >= 0) {
    ReadResult r = this->read_unit_(w.ac_unit, AC_BASE, AC_SPAN, w.ac.data(), exc);
    w.ac_ok = r == ReadResult::OK;
    if (r == ReadResult::IO_ERROR)
      io_ok = false;
    else if (r == ReadResult::EXCEPTION) {
      ESP_LOGD(TAG, "AC charger answered with exception 0x%02X", (unsigned) exc);
    }
  }
  if (io_ok && w.dc_unit != 0 && this->sock_ >= 0) {
    ReadResult r = this->read_unit_(w.dc_unit, DC_BASE, DC_SPAN, w.dc.data(), exc);
    w.dc_ok = r == ReadResult::OK;
    if (r == ReadResult::IO_ERROR)
      io_ok = false;
    else if (r == ReadResult::EXCEPTION) {
      ESP_LOGD(TAG, "DC charger answered with exception 0x%02X", (unsigned) exc);
    }
  }

  if (!io_ok) {
    w.ac_ok = false;
    w.dc_ok = false;
    this->reconnect_();
    if (++this->ev_failures_ >= 2) {
      ESP_LOGW(TAG, "EV charger not answering, trying again in %us", (unsigned) (EV_BACKOFF_MS / 1000));
      this->ev_retry_at_ = millis() + EV_BACKOFF_MS;
      if (this->ev_retry_at_ == 0)
        this->ev_retry_at_ = 1;
      this->ev_failures_ = 0;
    }
    return false;
  }
  this->ev_failures_ = 0;
  return true;
}

void SigenHub::publish_ev_() {
  const EvRegs &e = this->ev_pub_;
  const bool found = e.ac_unit != 0 || e.dc_unit != 0;
  const bool found_changed = !this->ev_published_once_ || found != this->ev_found_;
  this->ev_found_ = found;

  EvState st = found ? EV_UNAVAILABLE : EV_NONE;
  float power = NAN, soc = NAN, session = NAN, total = NAN;
  this->ev_ac_power_ = 0;
  this->ev_dc_power_ = 0;
  // Priority when an AC and a DC charger are both present
  auto rank = [](EvState s) -> int {
    static const int order[] = {0, 2, 3, 5, 6, 4, 1};
    return order[s];
  };
  auto merge = [&](EvState s) {
    if (rank(s) > rank(st) || st == EV_UNAVAILABLE)
      st = s;
  };

  if (e.ac_ok) {
    const float p = (float) s32_at(&e.ac[3]);  // 32003, kW x1000 = W
    const float t = (float) u32_at(&e.ac[1]) * 0.01f;
    EvState s;
    switch (e.ac[0]) {  // IEC 61851-1 state
      case 2:  // B1
      case 3:  // B2
      case 4:  // C1
        s = EV_PLUGGED;
        break;
      case 5:  // C2
        s = EV_CHARGING;
        break;
      case 6:  // F
      case 7:  // E
        s = EV_FAULT;
        break;
      default:  // initialising, A1/A2
        s = EV_UNPLUGGED;
        break;
    }
    if (p > 100.0f && s != EV_FAULT)
      s = EV_CHARGING;
    merge(s);
    this->ev_ac_power_ = p;
    power = p;
    total = t;
  }

  if (e.dc_ok) {
    const float p = (float) s32_at(&e.dc[2]);  // 31502, kW x1000 = W
    EvState s;
    switch (e.dc[13]) {  // 31513 running state
      case 0x00:
        s = EV_UNPLUGGED;
        break;
      case 0x03:
        s = p < -100.0f ? EV_DISCHARGING : EV_CHARGING;
        break;
      case 0x04:
        s = EV_FAULT;
        break;
      case 0x07:
        s = EV_UNAVAILABLE;
        break;
      default:  // occupied, preparing, scheduled, ended
        s = EV_PLUGGED;
        break;
    }
    merge(s);
    this->ev_dc_power_ = p;
    power = std::isnan(power) ? p : power + p;
    soc = e.dc[4] * 0.1f;
    session = (float) u32_at(&e.dc[5]) * 0.01f;
    const float t = (float) u32_at(&e.dc[19]) * 0.01f;
    total = std::isnan(total) ? t : total + t;
    // No car connected: the vehicle SOC register is meaningless
    if (s == EV_UNPLUGGED || s == EV_UNAVAILABLE)
      soc = NAN;
  }

  if (found && !e.ac_ok && !e.dc_ok)
    st = EV_UNAVAILABLE;

  // A charger that briefly stops answering keeps its last power for the home and battery
  // figures, so a dropout does not make the house look like it suddenly uses the car's power.
  const uint32_t now = millis();
  if (e.ac_ok) {
    this->ev_ac_hold_ = this->ev_ac_power_;
    this->ev_ac_hold_ms_ = now;
  } else if (e.ac_unit != 0 && this->ev_ac_hold_ms_ != 0 && now - this->ev_ac_hold_ms_ < EV_HOLD_MS) {
    this->ev_ac_power_ = this->ev_ac_hold_;
  }
  if (e.dc_ok) {
    this->ev_dc_hold_ = this->ev_dc_power_;
    this->ev_dc_hold_ms_ = now;
  } else if (e.dc_unit != 0 && this->ev_dc_hold_ms_ != 0 && now - this->ev_dc_hold_ms_ < EV_HOLD_MS) {
    this->ev_dc_power_ = this->ev_dc_hold_;
  }

  const EvState prev = this->ev_state_;
  this->ev_state_ = st;
  this->ev_power_ = power;
  this->ev_soc_ = soc;

  if (this->ev_power_sensor_ != nullptr && !std::isnan(power))
    this->ev_power_sensor_->publish_state(power);
  if (this->ev_soc_sensor_ != nullptr && !std::isnan(soc))
    this->ev_soc_sensor_->publish_state(soc);
  if (this->ev_session_sensor_ != nullptr && !std::isnan(session))
    this->ev_session_sensor_->publish_state(session);
  if (this->ev_total_sensor_ != nullptr && !std::isnan(total) && total > 0)
    this->ev_total_sensor_->publish_state(total);

#ifdef USE_BINARY_SENSOR
  if (found_changed && this->ev_found_sensor_ != nullptr)
    this->ev_found_sensor_->publish_state(found);
  if (this->ev_plugged_sensor_ != nullptr && (found_changed || st != prev)) {
    const bool plugged = st == EV_PLUGGED || st == EV_CHARGING || st == EV_DISCHARGING;
    this->ev_plugged_sensor_->publish_state(plugged);
  }
#endif
#ifdef USE_TEXT_SENSOR
  if (this->ev_status_sensor_ != nullptr && (found_changed || st != prev))
    this->ev_status_sensor_->publish_state(ev_state_text(st));
  if (this->ev_type_sensor_ != nullptr && found_changed) {
    const char *t = e.ac_unit && e.dc_unit ? "AC + DC" : (e.ac_unit ? "AC" : (e.dc_unit ? "DC" : "None"));
    this->ev_type_sensor_->publish_state(t);
  }
#endif
  (void) prev;
  this->ev_published_once_ = true;
}

void SigenHub::publish_all_() {
  for (auto &rs : this->register_sensors_) {
    double v;
    if (this->get_value_(rs.address, rs.type, v))
      rs.sensor->publish_state(static_cast<float>(v * rs.scale));
  }

  this->publish_ev_();

  double pv = 0, tp = 0, grid = 0, load = 0, ess = 0, gen_load = 0;
  const bool has_pv = this->get_value_(30035, REG_S32, pv);
  const bool has_tp = this->get_value_(30194, REG_S32, tp);
  const bool has_grid = this->get_value_(30005, REG_S32, grid);
  const bool has_load = this->get_value_(30284, REG_S32, load);
  const bool has_ess = this->get_value_(30037, REG_S32, ess);
  const bool has_gen = this->get_value_(30282, REG_S32, gen_load);

  const double total_pv = (has_pv ? pv : 0.0) + (has_tp ? tp : 0.0);

  if (this->total_pv_power_sensor_ != nullptr && (has_pv || has_tp))
    this->total_pv_power_sensor_->publish_state(static_cast<float>(total_pv));

  // Temperatures (degC x10). 0x7FFF / 0x8000 and silly values mean "not available".
  auto temp_ok = [](double t) { return t > -400.0 && t < 1200.0; };
  if (this->battery_temp_sensor_ != nullptr) {
    double bt = 0;
    if (this->get_value_(30286, REG_S16, bt) && temp_ok(bt) && bt != 0.0) {
      this->battery_temp_sensor_->publish_state(static_cast<float>(bt * 0.1));
    } else if (this->ev_pub_.inv_cell_ok && temp_ok(this->ev_pub_.inv_cell)) {
      this->battery_temp_sensor_->publish_state(this->ev_pub_.inv_cell * 0.1f);
    }
  }
  if (this->inverter_temp_sensor_ != nullptr && this->ev_pub_.inv_temp_ok && temp_ok(this->ev_pub_.inv_temp))
    this->inverter_temp_sensor_->publish_state(this->ev_pub_.inv_temp * 0.1f);

  // Home = total load minus the AC charger, so the car is not counted twice
  // (same approach as the Sigenergy Modbus integration).
  if (this->home_power_sensor_ != nullptr && has_load)
    this->home_power_sensor_->publish_state(static_cast<float>(std::max(load - this->ev_ac_power_, 0.0)));

  // Battery power derived as PV + grid - load (charging positive). A DC charger draws from
  // the inverter's DC side, outside the AC load, so it is taken off as well.
  // Raw ESS register 30037 includes the system's own draw, so it is only a fallback.
  if (this->battery_power_sensor_ != nullptr) {
    if ((has_pv || has_tp) && has_grid && has_load) {
      this->battery_power_sensor_->publish_state(static_cast<float>(total_pv + grid - load - this->ev_dc_power_));
    } else if (has_ess) {
      this->battery_power_sensor_->publish_state(static_cast<float>(ess));
    }
  }

  // Beta: log the raw numbers once a minute while a car is charging, so testers can confirm
  // whether the Sigenergy total load includes the charger.
  if (this->ev_found_ && std::fabs(this->ev_ac_power_ + this->ev_dc_power_) > 100.0f) {
    const uint32_t now = millis();
    if (now - this->ev_log_ms_ > 60000UL || this->ev_log_ms_ == 0) {
      this->ev_log_ms_ = now;
      ESP_LOGI(TAG,
               "EV check: total load %.0f W, general load %.0f W, AC charger %.0f W, DC charger %.0f W, "
               "PV %.0f W, grid %.0f W, ESS raw %.0f W",
               has_load ? load : NAN, has_gen ? gen_load : NAN, this->ev_ac_power_, this->ev_dc_power_, total_pv,
               has_grid ? grid : NAN, has_ess ? ess : NAN);
    }
  }
}

}  // namespace sigen
}  // namespace esphome
