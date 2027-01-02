# Build with: west build -b esp32c3_supermini --sysbuild app
# or, for Thread: west build -b esp32c6_devkitc/esp32c6/hpcore --sysbuild app
# See README.md for the rest.
cmake_minimum_required(VERSION 3.25)
# Sends PW_LOG lines to the platform. Only for a project with no Pigweed settings of its own.
include("${CMAKE_CURRENT_LIST_DIR}/../third_party/modules/lib/fwlaunch/cmake/pigweed_defaults.cmake")
# The fwlaunch SDK and this product's code come in as Zephyr modules, from manifest/west.yml.
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_board)

target_sources(app PRIVATE
  src/light.cc src/main.cc src/network.cc src/roots.cc src/shell.cc src/watchdog.cc)
if(CONFIG_WIFI)
  target_sources(app PRIVATE src/wifi.cc)
else()
  target_sources(app PRIVATE src/thread.cc)
endif()
target_link_libraries(app PRIVATE test_board_sdk pw_assert.check pw_log)

# What goes where in flash, for the tools that set boards up.
dt_nodelabel(_boot NODELABEL boot_partition REQUIRED)
dt_nodelabel(_slot0 NODELABEL slot0_partition REQUIRED)
dt_nodelabel(_factory NODELABEL factory_partition REQUIRED)
foreach(_partition boot slot0 factory)
  dt_reg_addr(_${_partition}_offset PATH "${_${_partition}}")
endforeach()
file(GENERATE OUTPUT "${ZEPHYR_BINARY_DIR}/flasher_args.json" CONTENT
"{
  \"flash_files\": {
    \"${_boot_offset}\": \"../../mcuboot/zephyr/zephyr.bin\",
    \"${_slot0_offset}\": \"${CONFIG_KERNEL_BIN_NAME}.signed.bin\"
  },
  \"factory_offset\": \"${_factory_offset}\",
  \"extra_esptool_args\": { \"chip\": \"${CONFIG_SOC}\" }
}
")
