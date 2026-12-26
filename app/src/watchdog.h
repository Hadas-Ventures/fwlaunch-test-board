#pragma once

// Restarts the device if anything keeps the processor busy for 5 seconds. Call it first: new
// firmware that hangs before this would never return to the old one.
void StartWatchdog();
