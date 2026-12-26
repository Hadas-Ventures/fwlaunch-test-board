#include "light.h"

#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>

#if DT_HAS_ALIAS(pwm_led0)

namespace {
const pwm_dt_spec light = PWM_DT_SPEC_GET(DT_ALIAS(pwm_led0));
}

void Light::Start() { Show(0); }
void Light::Show(uint32_t percent) { pwm_set_pulse_dt(&light, light.period / 100 * percent); }

#else

void Light::Start() {}
void Light::Show(uint32_t) {}

#endif

void Light::Blink(uint32_t times) {
  for (uint32_t i = 0; i < times; ++i) {
    Show(100);
    k_msleep(150);
    Show(0);
    k_msleep(250);
  }
}
