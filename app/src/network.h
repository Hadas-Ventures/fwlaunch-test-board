#pragma once

#include <cstdint>

#include "factory.h"

// Connects now, and again whenever the connection drops. Does not wait.
void StartNetwork(const Factory& factory);

// Wi-Fi signal strength, or 0 if there is none.
int32_t SignalDbm();
