#include "network.h"

#include <cstring>

#include <zephyr/kernel.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/sntp.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/sys/clock.h>

#if CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER > 0
#include <esp_wifi.h>
#endif

namespace {

wifi_connect_req_params wifi{};
net_mgmt_event_callback wifi_events;

void Join(k_work*);
K_WORK_DELAYABLE_DEFINE(join, Join);

void Join(k_work*) {
  if (net_mgmt(NET_REQUEST_WIFI_CONNECT, net_if_get_wifi_sta(), &wifi, sizeof(wifi)) != 0) {
    k_work_schedule(&join, K_SECONDS(2));
  }
#if CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER > 0
  esp_wifi_set_max_tx_power(CONFIG_TEST_BOARD_WIFI_MAX_TX_POWER);
#endif
}

void OnWifi(net_mgmt_event_callback* event, uint64_t kind, net_if* interface) {
  if (kind == NET_EVENT_WIFI_CONNECT_RESULT &&
      static_cast<const wifi_status*>(event->info)->status == 0) {
    net_dhcpv4_restart(interface);
  } else {
    k_work_schedule(&join, K_SECONDS(2));
  }
}

void Connect(const Factory& factory) {
  // Wi-Fi names and passwords may fill these completely, but the factory adds a zero.
  wifi.ssid = reinterpret_cast<const uint8_t*>(factory.wifi_name);
  wifi.ssid_length = static_cast<uint8_t>(std::strlen(factory.wifi_name));
  wifi.psk = reinterpret_cast<const uint8_t*>(factory.wifi_password);
  wifi.psk_length = static_cast<uint8_t>(std::strlen(factory.wifi_password));
  wifi.security = wifi.psk_length > 0 ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE;
  wifi.channel = WIFI_CHANNEL_ANY;
  wifi.band = WIFI_FREQ_BAND_2_4_GHZ;
  wifi.mfp = WIFI_MFP_OPTIONAL;
  net_mgmt_init_event_callback(&wifi_events, OnWifi,
                               NET_EVENT_WIFI_CONNECT_RESULT | NET_EVENT_WIFI_DISCONNECT_RESULT);
  net_mgmt_add_event_callback(&wifi_events);
  net_dhcpv4_start(net_if_get_wifi_sta());
  k_work_schedule(&join, K_NO_WAIT);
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

void StartNetwork(const Factory& factory) {
  Connect(factory);
  k_thread_create(&time_thread, time_stack, K_THREAD_STACK_SIZEOF(time_stack), KeepTime,
                  const_cast<char*>(factory.time_server), nullptr, nullptr, 12, 0, K_NO_WAIT);
  k_thread_name_set(&time_thread, "time");
}
