#include "factory.h"

#include <cstring>

#include <zephyr/storage/flash_map.h>

// Google Pigweed
#define PW_LOG_MODULE_NAME "BOARD"
#include "pw_assert/check.h"

const Factory& LoadFactory() {
  static Factory factory;
  static_assert(alignof(Factory) == 1);
  char mark[8];
  const flash_area* area = nullptr;
  PW_CHECK_INT_EQ(flash_area_open(PARTITION_ID(factory_partition), &area), 0);
  PW_CHECK_INT_EQ(flash_area_read(area, 0, mark, sizeof(mark)), 0);
  PW_CHECK_INT_EQ(std::memcmp(mark, "DUSKFACT", sizeof(mark)), 0);
  PW_CHECK_INT_EQ(flash_area_read(area, sizeof(mark), &factory, sizeof(factory)), 0);
  flash_area_close(area);
  return factory;
}
