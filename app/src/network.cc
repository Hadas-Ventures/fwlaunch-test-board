// Starts the network and keeps the time. wifi.cc or thread.cc does the joining.
#include "network.h"

#include <cerrno>

#include <zephyr/kernel.h>
#include <zephyr/net/sntp.h>
#include <zephyr/sys/clock.h>

#ifdef CONFIG_FWLAUNCH_OPENTHREAD
#include <zephyr/net/socket.h>

#include "fwlaunch_zephyr/thread.h"
#endif

namespace {

#ifdef CONFIG_FWLAUNCH_OPENTHREAD
// Zephyr's own lookup knows nothing of NAT64, which most time servers need.
int AskTime(const char* server, sntp_time* time) {
  net_sockaddr_in6 address;
  if (!fwlaunch::zephyr::ResolveOverThread(server, 123, address)) return -EHOSTUNREACH;
  return sntp_simple_addr(reinterpret_cast<net_sockaddr*>(&address), sizeof(address), 10'000, time);
}
#else
int AskTime(const char* server, sntp_time* time) { return sntp_simple(server, 3000, time); }
#endif

// Updates and commands need the time.
void KeepTime(void* server, void*, void*) {
  while (true) {
    sntp_time time;
    if (AskTime(static_cast<const char*>(server), &time) != 0) {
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

void StartNetwork(const char* time_server) {
  StartRadio();
  k_thread_create(&time_thread, time_stack, K_THREAD_STACK_SIZEOF(time_stack), KeepTime,
                  const_cast<char*>(time_server), nullptr, nullptr, 12, 0, K_NO_WAIT);
  k_thread_name_set(&time_thread, "time");
}
