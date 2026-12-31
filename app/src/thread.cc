// Joins the Thread network that the board's owner set on the console. OpenThread keeps the
// network in the board's settings, across restarts and updates, and finds it again by itself.
#include "network.h"

#include <cstring>

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/link.h>
#include <openthread/thread.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

namespace {

class OpenThreadLock {
 public:
  OpenThreadLock() { openthread_mutex_lock(); }
  ~OpenThreadLock() { openthread_mutex_unlock(); }
  OpenThreadLock(const OpenThreadLock&) = delete;
  OpenThreadLock& operator=(const OpenThreadLock&) = delete;
};

// A copy that stays readable while OpenThread changes its own.
char name[OT_NETWORK_NAME_MAX_SIZE + 1];

// These need the lock.

bool Join(otInstance* instance) {
  // Always listening, and told everything that border routers offer.
  const otLinkModeConfig mode{
      .mRxOnWhenIdle = true, .mDeviceType = false, .mNetworkData = true};
  return otThreadSetLinkMode(instance, mode) == OT_ERROR_NONE &&
         otIp6SetEnabled(instance, true) == OT_ERROR_NONE &&
         otThreadSetEnabled(instance, true) == OT_ERROR_NONE;
}

void Leave(otInstance* instance) {
  otThreadSetEnabled(instance, false);
  otIp6SetEnabled(instance, false);
}

void ReadName(otInstance* instance) {
  std::memset(name, 0, sizeof(name));
  otOperationalDataset dataset;
  if (otDatasetIsCommissioned(instance) && otDatasetGetActive(instance, &dataset) == OT_ERROR_NONE) {
    std::strncpy(name, dataset.mNetworkName.m8, sizeof(name) - 1);
  }
  std::memset(&dataset, 0, sizeof(dataset));
}

// What a device needs to join without help.
bool IsWhole(const otOperationalDatasetTlvs& tlvs) {
  otOperationalDataset dataset;
  const bool whole = otDatasetParseTlvs(&tlvs, &dataset) == OT_ERROR_NONE &&
                     dataset.mComponents.mIsActiveTimestampPresent &&
                     dataset.mComponents.mIsNetworkKeyPresent &&
                     dataset.mComponents.mIsNetworkNamePresent &&
                     dataset.mComponents.mIsExtendedPanIdPresent &&
                     dataset.mComponents.mIsPanIdPresent && dataset.mComponents.mIsChannelPresent;
  std::memset(&dataset, 0, sizeof(dataset));
  return whole;
}

}  // namespace

SetThreadResult SetThread(std::string_view hex) {
  otOperationalDatasetTlvs tlvs{};
  if (hex.empty() || hex.size() % 2 != 0 || hex.size() / 2 > sizeof(tlvs.mTlvs) ||
      hex2bin(hex.data(), hex.size(), tlvs.mTlvs, sizeof(tlvs.mTlvs)) != hex.size() / 2) {
    return SetThreadResult::kNotHex;
  }
  tlvs.mLength = static_cast<uint8_t>(hex.size() / 2);
  SetThreadResult result = SetThreadResult::kNotADataset;
  if (IsWhole(tlvs)) {
    OpenThreadLock lock;
    otInstance* instance = openthread_get_default_instance();
    Leave(instance);
    const bool saved = otDatasetSetActiveTlvs(instance, &tlvs) == OT_ERROR_NONE &&
                       otDatasetIsCommissioned(instance);
    ReadName(instance);
    result = saved && Join(instance) ? SetThreadResult::kOk : SetThreadResult::kNotSaved;
  }
  std::memset(&tlvs, 0, sizeof(tlvs));
  return result;
}

bool ForgetThread() {
  OpenThreadLock lock;
  otInstance* instance = openthread_get_default_instance();
  Leave(instance);
  const bool forgotten = otInstanceErasePersistentInfo(instance) == OT_ERROR_NONE;
  // Its counters start again at zero. Under the old address, the same network would take the
  // board's messages for a replay, and ignore them for some minutes.
  otExtAddress address;
  sys_rand_get(address.m8, sizeof(address.m8));
  address.m8[0] = static_cast<uint8_t>((address.m8[0] & 0xfe) | 0x02);  // One device, made up.
  otLinkSetExtendedAddress(instance, &address);
  ReadName(instance);
  return forgotten && name[0] == '\0';
}

std::string_view NetworkName() { return name; }

const char* ThreadRole() {
  OpenThreadLock lock;
  return otThreadDeviceRoleToString(otThreadGetDeviceRole(openthread_get_default_instance()));
}

int32_t SignalDbm() {
  OpenThreadLock lock;
  otInstance* instance = openthread_get_default_instance();
  int8_t rssi = 0;
  if (otThreadGetDeviceRole(instance) != OT_DEVICE_ROLE_CHILD ||
      otThreadGetParentAverageRssi(instance, &rssi) != OT_ERROR_NONE) {
    return 0;
  }
  return rssi;
}

void StartRadio() {
  OpenThreadLock lock;
  otInstance* instance = openthread_get_default_instance();
  ReadName(instance);
  if (name[0] == '\0') {
    // On the console only: it is for whoever has the board in hand.
    printk("[test_board] No Thread network yet. Type: fw thread join <dataset>\n");
  } else {
    Join(instance);
  }
}
