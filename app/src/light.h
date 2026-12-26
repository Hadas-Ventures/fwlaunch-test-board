#pragma once

#include <cstdint>

// Shows a position from 0 (dark) to 100 (bright). Uses the PWM light
// with the devicetree alias pwm-led0, if there is one.
class Light {
 public:
  void Start();
  void Show(uint32_t percent);
  // Shows which version runs, so you can tell boards apart. Takes a moment.
  void Blink(uint32_t times);
};
