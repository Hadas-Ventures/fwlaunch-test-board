# MCUboot must know the same flash layout as the app.
if("${BOARD}/${BOARD_QUALIFIERS}" STREQUAL "esp32c6_devkitc/esp32c6/hpcore")
  set(mcuboot_EXTRA_DTC_OVERLAY_FILE "${CMAKE_CURRENT_LIST_DIR}/boards/esp32c6_4mb.overlay"
    CACHE INTERNAL "")
endif()
