// The "fw" commands on the board's console. Open the USB serial port, at any speed, and type
// "fw" and Tab to see them.
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include <cstdlib>
#include <cstring>
#include <string_view>

// Google Pigweed
#define PW_LOG_MODULE_NAME "SHELL"
#include "board.h"
#ifdef CONFIG_FWLAUNCH_OPENTHREAD
#include "fwlaunch_zephyr/thread.h"
#endif
#include "network.h"
#include "pw_assert/check.h"
#include "pw_log/log.h"

namespace {

TestBoard* board = nullptr;

bool Ready(const shell* sh) {
  if (board == nullptr) shell_warn(sh, "The board is still starting.");
  return board != nullptr;
}

int Flags(const shell* sh, size_t, char**) {
  if (Ready(sh)) board->PrintFlags();
  return 0;
}

int Status(const shell* sh, size_t, char**) {
  if (Ready(sh)) board->PrintStatus();
  return 0;
}

int Event(const shell* sh, size_t, char**) {
  if (Ready(sh)) board->SendRareEvent();
  return 0;
}

int Blink(const shell* sh, size_t argc, char** argv) {
  const long times = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 3;
  if (times < 1 || times > 20) {
    shell_error(sh, "Give a number from 1 to 20.");
    return -EINVAL;
  }
  if (Ready(sh)) board->Blink(static_cast<uint32_t>(times));
  return 0;
}

// Each way ends in a crash report on the platform, with the logs before it. The board starts
// again by itself.
int Crash(const shell* sh, size_t argc, char** argv) {
  const char* how = argc > 1 ? argv[1] : "assert";
  shell_print(sh, "Crashing: %s", how);
  PW_LOG_WARN("Crashing on purpose from the console");
  k_msleep(100);  // Lets the line reach the console.
  if (std::strcmp(how, "assert") == 0) {
    PW_CRASH("Crashed on purpose from the console");
  } else if (std::strcmp(how, "fault") == 0) {
    // Writes to an address that has no memory.
    *reinterpret_cast<volatile uint32_t*>(uintptr_t{4}) = 1;
  } else if (std::strcmp(how, "hang") == 0) {
    // The watchdog restarts it within 5 seconds.
    const unsigned key = irq_lock();
    while (true) asm volatile("");
    irq_unlock(key);
  }
  shell_error(sh, "Give assert, fault or hang.");
  return -EINVAL;
}

#ifdef CONFIG_WIFI

// Quote a name or password with spaces in it: fw wifi join "My network" "my password".
int WifiJoin(const shell* sh, size_t argc, char** argv) {
  const std::string_view password = argc > 2 ? argv[2] : "";
  if (!SetWifi(argv[1], password)) {
    shell_error(sh, "Give a name of up to 32 letters, and a password of 8 to 64, or none.");
    return -EINVAL;
  }
  shell_print(sh, "Saved. Joining %s. fw status shows when it is connected.", argv[1]);
  return 0;
}

int WifiForget(const shell* sh, size_t, char**) {
  ForgetWifi();
  shell_print(sh, "Forgot the Wi-Fi.");
  return 0;
}

int Wifi(const shell* sh, size_t, char**) {
  const std::string_view name = NetworkName();
  if (name.empty()) {
    shell_print(sh, "No Wi-Fi yet. Type: fw wifi join \"<name>\" \"<password>\"");
  } else {
    shell_print(sh, "%.*s, %d dBm", static_cast<int>(name.size()), name.data(),
                static_cast<int>(SignalDbm()));
  }
  return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
    wifi_commands,
    SHELL_CMD_ARG(join, NULL, "Save a Wi-Fi and join it: <name> [password].", WifiJoin, 2, 1),
    SHELL_CMD(forget, NULL, "Leave the Wi-Fi, and forget it.", WifiForget),
    SHELL_SUBCMD_SET_END);
#define NETWORK_COMMAND SHELL_CMD(wifi, &wifi_commands, "The Wi-Fi this board joins.", Wifi)

#else  // Thread

int ThreadJoin(const shell* sh, size_t, char** argv) {
  const SetThreadResult result = SetThread(argv[1]);
  // The console has shown it once, as you typed it. Do not keep a copy.
  std::memset(argv[1], 0, std::strlen(argv[1]));
  switch (result) {
    case SetThreadResult::kOk:
      break;
    case SetThreadResult::kNotHex:
      shell_error(sh, "Give the network's dataset in hex: up to 508 digits, all on one line.");
      return -EINVAL;
    case SetThreadResult::kNotADataset:
      shell_error(sh, "That is not a whole dataset. It must have the network's key, name, IDs "
                      "and channel.");
      return -EINVAL;
    case SetThreadResult::kNotSaved:
      shell_error(sh, "Could not save it.");
      return -EIO;
  }
  const std::string_view name = NetworkName();
  shell_print(sh, "Saved. Joining %.*s. fw thread shows when it has.", static_cast<int>(name.size()),
              name.data());
  return 0;
}

int ThreadForget(const shell* sh, size_t, char**) {
  if (!ForgetThread()) {
    shell_error(sh, "Could not forget the Thread network.");
    return -EIO;
  }
  shell_print(sh, "Forgot the Thread network.");
  return 0;
}

int Thread(const shell* sh, size_t, char**) {
  const std::string_view name = NetworkName();
  if (name.empty()) {
    shell_print(sh, "No Thread network yet. Type: fw thread join <dataset>");
    return 0;
  }
  shell_print(sh, "%.*s, %s, %d dBm", static_cast<int>(name.size()), name.data(), ThreadRole(),
              static_cast<int>(SignalDbm()));
  const fwlaunch::zephyr::ThreadReach reach = fwlaunch::zephyr::GetThreadReach();
  if (!reach.attached) return 0;
  // What decides whether this board can reach fwlaunch.com.
  shell_print(sh, "IPv4 servers through NAT64: %s. IPv6 to the internet: %s. DNS in the border "
                  "router: %s.",
              reach.nat64 ? "yes" : "no", reach.global_ipv6 ? "yes" : "no",
              reach.dns ? "yes" : "no");
  if (!reach.nat64) {
    shell_warn(sh, "Without NAT64 this board cannot reach fwlaunch.com, which has only IPv4.");
  }
  return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
    thread_commands,
    SHELL_CMD_ARG(join, NULL, "Save a Thread network and join it: <dataset in hex>.", ThreadJoin,
                  2, 0),
    SHELL_CMD(forget, NULL, "Leave the Thread network, and forget it.", ThreadForget),
    SHELL_SUBCMD_SET_END);
#define NETWORK_COMMAND \
  SHELL_CMD(thread, &thread_commands, "The Thread network this board joins, and what it reaches.", \
            Thread)

#endif

SHELL_STATIC_SUBCMD_SET_CREATE(
    fw_commands,
    SHELL_CMD(status, NULL, "Version, device ID, connection, signal and temperature.",
              Status),
    SHELL_CMD(flags, NULL, "Each flag's value now. An experiment's variant shows as its value.",
              Flags),
    SHELL_CMD(event, NULL, "Send the rare event now.", Event),
    NETWORK_COMMAND,
    SHELL_CMD_ARG(blink, NULL, "Blink the light [times, 1 to 20].", Blink, 1, 1),
    SHELL_CMD_ARG(crash, NULL,
                  "Crash on purpose: assert (the default), fault, or hang for the watchdog.", Crash,
                  1, 1),
    SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(fw, &fw_commands, "The test board", NULL);

}  // namespace

void SetTestBoard(TestBoard& next) { board = &next; }
