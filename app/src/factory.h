// What the factory wrote to this board, after the 8 letters "DUSKFACT", in the partition named
// "factory" in boards/factory.overlay. None of it is in the firmware, so all boards run one
// image. fwlaunch.com's own board tool writes the same layout.
#pragma once

#include <array>
#include <cstddef>

// Only bytes, so there are no gaps between the fields.
struct Factory {
  char device_id[65];
  char product_id[65];
  char revision[17];
  char certificate[2048];
  char private_key[512];
  std::array<std::byte, 65> platform_key;
  std::array<std::byte, 65> brand_key;
  char gateway_host[128];
  // The certificate authority of the gateway and the download server.
  char ca[1024];
  char time_server[128];
  // Real products get these from the customer, during Matter commissioning.
  char wifi_name[33];
  char wifi_password[65];
};

// Stops the firmware if anything is missing.
const Factory& LoadFactory();
