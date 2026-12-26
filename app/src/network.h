#pragma once

#include <cstdint>
#include <string_view>

// Joins the Wi-Fi saved on the board, and again whenever the connection drops, and keeps the
// time from `time_server`. Does not wait. Call after fwlaunch::zephyr::Init(), which starts
// the board's settings.
void StartNetwork(const char* time_server);

// Saves the Wi-Fi to join, and joins it now. An empty password means an open network. False if
// the name or password is too long, or it could not be saved.
bool SetWifi(std::string_view name, std::string_view password);

// Leaves the Wi-Fi, and forgets it.
void ForgetWifi();

// The saved Wi-Fi's name, empty if there is none.
std::string_view WifiName();

// Wi-Fi signal strength, or 0 if there is none.
int32_t SignalDbm();
