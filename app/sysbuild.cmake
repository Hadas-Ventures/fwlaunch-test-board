# MCUboot must know the same flash layout as the app.
if("${BOARD}${BOARD_QUALIFIERS}" STREQUAL "esp32c6_devkitc/esp32c6/hpcore")
  add_overlay_dts(mcuboot "${CMAKE_CURRENT_LIST_DIR}/boards/esp32c6_4mb.overlay")
endif()
