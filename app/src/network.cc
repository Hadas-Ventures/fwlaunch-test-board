#include "network.h"

#include <cerrno>
#include <cstring>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/sntp.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/clock.h>

#if CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER > 0
#include <esp_wifi.h>
#endif

namespace {

// The board's owner sets these on the console, and they stay across restarts and updates.
constexpr char kNameKey[] = "board/wifi/name";
constexpr char kPasswordKey[] = "board/wifi/password";

// With room for the zero at the end.
char name[WIFI_SSID_MAX_LEN + 1];
char password[WIFI_PSK_MAX_LEN + 1];

K_MUTEX_DEFINE(lock);
wifi_connect_req_params wifi{};
net_mgmt_event_callback wifi_events;

void Join(k_work*);
K_WORK_DELAYABLE_DEFINE(join, Join);

// Joining or already joined. Asking again would restart the connection, and with it DHCP,
// so the board would never get an address.
bool Busy() {
  wifi_iface_status status{};
  return net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, net_if_get_wifi_sta(), &status, sizeof(status)) == 0 &&
         status.state >= WIFI_STATE_SCANNING;
}

void Join(k_work*) {
  k_mutex_lock(&lock, K_FOREVER);
  if (name[0] == '\0' || Busy()) {
    k_mutex_unlock(&lock);
    return;
  }
  wifi.ssid = reinterpret_cast<const uint8_t*>(name);
  wifi.ssid_length = static_cast<uint8_t>(std::strlen(name));
  wifi.psk = reinterpret_cast<const uint8_t*>(password);
  wifi.psk_length = static_cast<uint8_t>(std::strlen(password));
  wifi.security = wifi.psk_length > 0 ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE;
  wifi.channel = WIFI_CHANNEL_ANY;
  wifi.band = WIFI_FREQ_BAND_2_4_GHZ;
  wifi.mfp = WIFI_MFP_OPTIONAL;
  const int result = net_mgmt(NET_REQUEST_WIFI_CONNECT, net_if_get_wifi_sta(), &wifi, sizeof(wifi));
  k_mutex_unlock(&lock);
  if (result != 0 && result != -EALREADY && result != -EINPROGRESS) {
    k_work_schedule(&join, K_SECONDS(2));
  }
#if CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER > 0
  esp_wifi_set_max_tx_power(CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER);
#endif
}

// Joins again after losing the network or failing to join. Leave() cancels the retry, and
// ForgetWifi() leaves no name to join. The Wi-Fi driver gets the address itself
// (CONFIG_WIFI_STA_AUTO_DHCPV4), and reports success once it has one: restarting DHCP here
// would start that over, again and again.
void OnWifi(net_mgmt_event_callback* event, uint64_t kind, net_if*) {
  if (kind == NET_EVENT_WIFI_CONNECT_RESULT &&
      static_cast<const wifi_status*>(event->info)->status == 0) {
    return;
  }
  k_work_schedule(&join, K_SECONDS(5));
}

void Leave() {
  k_work_cancel_delayable(&join);
  net_mgmt(NET_REQUEST_WIFI_DISCONNECT, net_if_get_wifi_sta(), nullptr, 0);
}

// Updates and commands need the time.
void KeepTime(void* server, void*, void*) {
  while (true) {
    sntp_time time;
    if (sntp_simple(static_cast<const char*>(server), 3000, &time) != 0) {
      k_msleep(1000);
      continue;
    }
    timespec now{};
    now.tv_sec = static_cast<time_t>(time.seconds);
    now.tv_nsec = static_cast<long>((uint64_t{time.fraction} * 1'000'000'000) >> 32);
    sys_clock_settime(SYS_CLOCK_REALTIME, &now);
    k_sleep(K_HOURS(1));
  }
}
K_THREAD_STACK_DEFINE(time_stack, 3072);
k_thread time_thread;

}  // namespace

int32_t SignalDbm() {
  wifi_iface_status status{};
  if (net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, net_if_get_wifi_sta(), &status, sizeof(status)) == 0 &&
      status.state == WIFI_STATE_COMPLETED) {
    return status.rssi;
  }
  return 0;
}

bool SetWifi(std::string_view new_name, std::string_view new_password) {
  if (new_name.empty() || new_name.size() >= sizeof(name) || new_password.size() >= sizeof(password) ||
      (!new_password.empty() && new_password.size() < 8)) {
    return false;
  }
  Leave();
  k_mutex_lock(&lock, K_FOREVER);
  std::memset(name, 0, sizeof(name));
  std::memset(password, 0, sizeof(password));
  new_name.copy(name, new_name.size());
  new_password.copy(password, new_password.size());
  const bool saved = settings_save_one(kNameKey, name, new_name.size()) == 0 &&
                     settings_save_one(kPasswordKey, password, new_password.size()) == 0;
  k_mutex_unlock(&lock);
  k_work_schedule(&join, K_NO_WAIT);
  return saved;
}

void ForgetWifi() {
  Leave();
  k_mutex_lock(&lock, K_FOREVER);
  std::memset(name, 0, sizeof(name));
  std::memset(password, 0, sizeof(password));
  settings_delete(kNameKey);
  settings_delete(kPasswordKey);
  k_mutex_unlock(&lock);
}

std::string_view WifiName() { return name; }

void StartNetwork(const char* time_server) {
  // Each fits with a zero to spare, which stays.
  settings_load_one(kNameKey, name, sizeof(name) - 1);
  settings_load_one(kPasswordKey, password, sizeof(password) - 1);
  net_mgmt_init_event_callback(&wifi_events, OnWifi,
                               NET_EVENT_WIFI_CONNECT_RESULT | NET_EVENT_WIFI_DISCONNECT_RESULT);
  net_mgmt_add_event_callback(&wifi_events);
  if (name[0] == '\0') {
    // On the console only: it is for whoever has the board in hand.
    printk("[test_board] No Wi-Fi yet. Type: fw wifi join \"<name>\" \"<password>\"\n");
  } else {
    k_work_schedule(&join, K_NO_WAIT);
  }
  k_thread_create(&time_thread, time_stack, K_THREAD_STACK_SIZEOF(time_stack), KeepTime,
                  const_cast<char*>(time_server), nullptr, nullptr, 12, 0, K_NO_WAIT);
  k_thread_name_set(&time_thread, "time");
}
