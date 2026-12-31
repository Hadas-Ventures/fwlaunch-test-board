#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Joins the Wi-Fi or Thread network saved on the board, and again whenever the connection drops,
// and keeps the time from `time_server`. Does not wait. Call after fwlaunch::zephyr::Init(),
// which starts the board's settings.
void StartNetwork(const char* time_server);

// The saved network's name, empty if there is none.
std::string_view NetworkName();

// Signal strength, or 0 if there is none.
int32_t SignalDbm();

// In wifi.cc or thread.cc: joins the saved network.
void StartRadio();

#ifdef CONFIG_WIFI

inline constexpr char kNetworkKind[] = "Wi-Fi";

// Saves the Wi-Fi to join, and joins it now. An empty password means an open network. False if
// the name or password is too long, or it could not be saved.
bool SetWifi(std::string_view name, std::string_view password);

// Leaves the Wi-Fi, and forgets it.
void ForgetWifi();

#else

inline constexpr char kNetworkKind[] = "Thread";

// Saves the Thread network to join, and joins it now. `dataset` is the network's operational
// dataset in hex, as border routers and their apps give it. It holds the network's key, so it is
// never printed.
enum class SetThreadResult { kOk, kNotHex, kNotADataset, kNotSaved };
SetThreadResult SetThread(std::string_view dataset);

// Leaves the Thread network, and forgets it. False if that failed.
bool ForgetThread();

// "child", "detached" and so on.
const char* ThreadRole();

#endif
