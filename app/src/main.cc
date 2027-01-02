// Hadas Ventures' test board: a bare ESP32-C3 or ESP32-C6 that uses every part of the SDK, so
// the platform can be tested end to end. The light follows flags, a rare event fires with a
// chance a flag sets, a heartbeat goes out every minute, and the console shows it all. See
// README.md.
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>

#include "board.h"

// Google Pigweed
#define PW_LOG_MODULE_NAME "BOARD"
#include "pw_assert/check.h"
#include "pw_log/log.h"
#include "pw_status/status.h"
// Our SDK
#include "fwlaunch/client.h"
#include "fwlaunch/events.h"
#include "fwlaunch/flags.h"
#include "fwlaunch_zephyr/zephyr.h"
// Generated from definition.json
#include "test_board.fwlaunch.h"
#include "test_board.rpc.pb.h"
// The board: its identity, network, watchdog and light
#include "fwlaunch_zephyr/factory.h"
#include "light.h"
#include "network.h"
#include "watchdog.h"
// This app
#include "roots.h"

// Zephyr's log prints on the console. PW_LOG goes to the platform, tokenized.
LOG_MODULE_REGISTER(board, LOG_LEVEL_INF);

#if K_HEAP_MEM_POOL_SIZE > 0 && defined(CONFIG_SYS_HEAP_RUNTIME_STATS)
extern "C" struct k_heap _system_heap;
#endif

namespace hadas {
namespace {

// The generated code, in the package the portal gave the product.
namespace test_board = ::hadas_ventures_ltd::test_board;
namespace flags = test_board::flags;
using fwlaunch::flags::Get;
using fwlaunch::flags::Use;

constexpr char kVersion[] = CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION;
constexpr int64_t kConsoleEveryMs = CONFIG_TEST_BOARD_CONSOLE_EVERY_SECONDS * 1000;
constexpr int64_t kHeartbeatEveryMs = CONFIG_TEST_BOARD_HEARTBEAT_SECONDS * 1000;
constexpr int32_t kStepMs = 20;

const char* PatternName(flags::LedPattern pattern) {
  switch (pattern) {
    case flags::LedPattern::kBlink:
      return "blink";
    case flags::LedPattern::kBreathe:
      return "breathe";
    case flags::LedPattern::kOff:
      return "off";
  }
  return "?";
}

#if DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(die_temp0))
const device* Thermometer() { return DEVICE_DT_GET(DT_ALIAS(die_temp0)); }
#else
const device* Thermometer() { return nullptr; }
#endif

K_THREAD_STACK_DEFINE(board_stack, 3072);

class Board : public TestBoard {
 public:
  void Start(std::string_view device_id) {
    device_id_ = device_id;
    if (button_.port != nullptr) gpio_pin_configure_dt(&button_, GPIO_INPUT);
    const auto run = [](void* self, void*, void*) { static_cast<Board*>(self)->Run(); };
    k_thread_create(&thread_, board_stack, K_THREAD_STACK_SIZEOF(board_stack), run, this, nullptr,
                    nullptr, 11, 0, K_NO_WAIT);
    k_thread_name_set(&thread_, "board");
  }

  void PrintFlags() const override {
    LOG_INF(
        "flags: rare_event_one_in=%u blink_period_ms=%u led_brightness_pct=%u "
        "led_pattern=%s temperature_offset_c=%d.%02d",
        static_cast<unsigned>(Get(flags::kRareEventOneIn)),
        static_cast<unsigned>(Get(flags::kBlinkPeriodMs)),
        static_cast<unsigned>(Get(flags::kLedBrightnessPct)), PatternName(Get(flags::kLedPattern)),
        Hundredths(Get(flags::kTemperatureOffsetC)) / 100,
        std::abs(Hundredths(Get(flags::kTemperatureOffsetC)) % 100));
  }

  void PrintStatus() const override {
    const int32_t dc = TemperatureDc();
    LOG_INF(
        "version %s, device %.*s, %s, %s %.*s %d dBm, up %u s, %d.%d C, rare events %u in %u "
        "rolls",
        kVersion, static_cast<int>(device_id_.size()), device_id_.data(),
        fwlaunch::Connected() ? "connected" : "not connected",
        kNetworkKind, static_cast<int>(NetworkName().size()), NetworkName().data(),
        static_cast<int>(SignalDbm()), static_cast<unsigned>(k_uptime_get() / 1000),
        static_cast<int>(dc / 10), static_cast<int>(std::abs(dc % 10)),
        static_cast<unsigned>(rare_events_), static_cast<unsigned>(rolls_));
  }

  void SendRareEvent() override {
    const uint32_t one_in = Use(flags::kRareEventOneIn);
    rare_events_ = rare_events_ + 1;
    LOG_INF("Rare event, one in %u, after %u rolls", static_cast<unsigned>(one_in),
            static_cast<unsigned>(rolls_since_));
    PW_LOG_INFO("Rare event, one in %u, after %u rolls", static_cast<unsigned>(one_in),
                static_cast<unsigned>(rolls_since_));
    fwlaunch::events::Log(test_board::RareEvent{one_in, rolls_since_});
    rolls_since_ = 0;
  }

  void Blink(uint32_t times) override { blinks_ = times; }

 private:
  [[noreturn]] void Run() {
    light_.Start();
    // Version 1.2.0 blinks twice, so you can tell versions apart.
    unsigned minor = 0;
    std::sscanf(kVersion, "%*u.%u", &minor);
    light_.Blink(minor);
    int64_t next_console = k_uptime_get() + kConsoleEveryMs;
    int64_t next_heartbeat = k_uptime_get() + kHeartbeatEveryMs;
    while (true) {
      const int64_t now = k_uptime_get();
      if (blinks_ > 0) {
        // No exchange(): this chip has no atomic instructions for it.
        const uint32_t times = blinks_;
        blinks_ = 0;
        light_.Blink(times);
      } else {
        ShowLight(now);
      }
      ReadButton(now);
      if (now >= next_console) {
        next_console = now + kConsoleEveryMs;
        PrintFlags();
        RollForRareEvent();
      }
      if (now >= next_heartbeat) {
        next_heartbeat = now + kHeartbeatEveryMs;
        SendHeartbeat();
      }
      k_msleep(kStepMs);
    }
  }

  void ShowLight(int64_t now) {
    const uint32_t brightness = Use(flags::kLedBrightnessPct);
    const uint32_t period = Use(flags::kBlinkPeriodMs);
    const uint32_t phase = static_cast<uint32_t>(now % period);
    switch (Use(flags::kLedPattern)) {
      case flags::LedPattern::kBlink:
        light_.Show(phase < period / 2 ? brightness : 0);
        break;
      case flags::LedPattern::kBreathe: {
        // Up for half the period, then down.
        const uint32_t half = period / 2;
        const uint32_t level = phase < half ? phase : period - phase;
        light_.Show(brightness * level / half);
        break;
      }
      case flags::LedPattern::kOff:
        light_.Show(0);
        break;
    }
  }

  // One roll each time the console prints: on average, one event every N rolls.
  void RollForRareEvent() {
    rolls_ = rolls_ + 1;
    rolls_since_ = rolls_since_ + 1;
    const uint32_t one_in = Get(flags::kRareEventOneIn);
    if (sys_rand32_get() % one_in == 0) SendRareEvent();
  }

  void SendHeartbeat() {
    const int32_t dc = TemperatureDc();
    const uint32_t uptime_s = static_cast<uint32_t>(k_uptime_get() / 1000);
    fwlaunch::events::Log(
        test_board::Heartbeat{uptime_s, FreeHeapBytes(), static_cast<uint32_t>(dc > 0 ? dc : 0)});
    PW_LOG_INFO("Heartbeat at %u s, %d tenths of a degree", static_cast<unsigned>(uptime_s),
                static_cast<int>(dc));
  }

  void ReadButton(int64_t now) {
    if (button_.port == nullptr) return;
    const bool down = gpio_pin_get_dt(&button_) == 1;
    if (down && pressed_at_ == 0) pressed_at_ = now;
    if (!down && pressed_at_ != 0) {
      const uint32_t held_ms = static_cast<uint32_t>(now - pressed_at_);
      pressed_at_ = 0;
      LOG_INF("Button held for %u ms", static_cast<unsigned>(held_ms));
      PW_LOG_INFO("Button held for %u ms", static_cast<unsigned>(held_ms));
      fwlaunch::events::Log(test_board::ButtonPressed{held_ms});
    }
  }

  // The chip's own temperature plus the flag's correction, in tenths of a degree. 0 without one.
  static int32_t TemperatureDc() {
    sensor_value value{};
    const device* thermometer = Thermometer();
    if (thermometer == nullptr || !device_is_ready(thermometer) ||
        sensor_sample_fetch(thermometer) != 0 ||
        sensor_channel_get(thermometer, SENSOR_CHAN_DIE_TEMP, &value) != 0) {
      return 0;
    }
    const float celsius = sensor_value_to_float(&value) + Get(flags::kTemperatureOffsetC);
    return static_cast<int32_t>(celsius * 10);
  }

  static int32_t Hundredths(float value) { return static_cast<int32_t>(value * 100); }

  static uint32_t FreeHeapBytes() {
#if K_HEAP_MEM_POOL_SIZE > 0 && defined(CONFIG_SYS_HEAP_RUNTIME_STATS)
    sys_memory_stats stats{};
    sys_heap_runtime_stats_get(&_system_heap.heap, &stats);
    return static_cast<uint32_t>(stats.free_bytes);
#else
    return 0;
#endif
  }

  const gpio_dt_spec button_ = GPIO_DT_SPEC_GET_OR(DT_ALIAS(sw0), gpios, {});
  std::string_view device_id_;
  k_thread thread_;
  Light light_;
  std::atomic<uint32_t> blinks_ = 0;
  int64_t pressed_at_ = 0;
  // Counters for the console. Only approximate if two threads count at once.
  volatile uint32_t rolls_ = 0;
  volatile uint32_t rolls_since_ = 0;
  volatile uint32_t rare_events_ = 0;
};
Board board;

// Commands from the platform.
class Service : public test_board::pw_rpc::nanopb::TestBoard::Service<Service> {
 public:
  pw::Status Blink(const hadas_ventures_ltd_test_board_BlinkRequest& request,
                   hadas_ventures_ltd_test_board_BlinkResponse&) {
    if (!test_board::InRange(request)) return pw::Status::InvalidArgument();
    board.Blink(request.times);
    return pw::OkStatus();
  }
  pw::Status SendRareEvent(const hadas_ventures_ltd_test_board_SendRareEventRequest& request,
                           hadas_ventures_ltd_test_board_SendRareEventResponse&) {
    if (!test_board::InRange(request)) return pw::Status::InvalidArgument();
    for (uint32_t i = 0; i < request.count; ++i) board.SendRareEvent();
    return pw::OkStatus();
  }
};
Service service;

void Main() {
  printk("[test_board] started %s\n", kVersion);
  StartWatchdog();
  // Written by `fwlaunch factory`. Without it the board cannot say who it is.
  const fwlaunch::zephyr::Factory* factory = fwlaunch::zephyr::ReadFactory();
  if (factory == nullptr) {
    printk("[test_board] No factory data. Set the board up with: fwlaunch factory\n");
    PW_CRASH("No factory data");
  }
  // A board set up for a computer's own platform names its certificate authority. Those set up
  // for fwlaunch.com do not, and use the public ones: the platform's, and the download server's.
  fwlaunch::zephyr::Config config =
      fwlaunch::zephyr::ConfigFrom(*factory, PlatformRoots(), DownloadRoots());
  config.signal_dbm = SignalDbm;
  PW_CHECK(fwlaunch::zephyr::Init(config));
  fwlaunch::RegisterService(service);
  PW_CHECK_OK(fwlaunch::Start({
      // Passes once the board runs. A failed self-test puts the old firmware back.
      .self_test = [] { return pw::OkStatus(); },
      .health_interval_ms = 30'000,
      .max_retry_ms = 10'000,
  }));
  board.Start(factory->device_id);
  StartNetwork(factory->time_server.data());
  SetTestBoard(board);
}

}  // namespace
}  // namespace hadas

int main() {
  hadas::Main();
  return 0;
}
