#include "watchdog.h"

#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>

#include "fwlaunch_zephyr/zephyr.h"
// Google Pigweed
#define PW_LOG_MODULE_NAME "BOARD"
#include "pw_assert/check.h"

namespace {

const device* const watchdog = DEVICE_DT_GET(DT_ALIAS(watchdog0));
K_THREAD_STACK_DEFINE(stack, 1024);
k_thread thread;

}  // namespace

void StartWatchdog() {
  wdt_timeout_cfg config{};
  config.window.max = 5000;
  config.flags = WDT_FLAG_RESET_SOC;
  config.callback = [](const device*, int) {
    fwlaunch::zephyr::RecordWatchdog();
    sys_reboot(SYS_REBOOT_WARM);
  };
  const int channel = wdt_install_timeout(watchdog, &config);
  PW_CHECK_INT_GE(channel, 0);
  PW_CHECK_INT_EQ(wdt_setup(watchdog, WDT_OPT_PAUSE_HALTED_BY_DBG), 0);
  // The lowest priority, so it only runs if everything else sometimes waits.
  const auto feed = [](void* own_channel, void*, void*) {
    while (true) {
      wdt_feed(watchdog, static_cast<int>(reinterpret_cast<intptr_t>(own_channel)));
      k_msleep(1000);
    }
  };
  k_thread_create(&thread, stack, K_THREAD_STACK_SIZEOF(stack), feed,
                  reinterpret_cast<void*>(static_cast<intptr_t>(channel)), nullptr, nullptr,
                  K_LOWEST_APPLICATION_THREAD_PRIO, 0, K_NO_WAIT);
  k_thread_name_set(&thread, "watchdog");
}
