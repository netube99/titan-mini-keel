# Titan Board Mini CPU0 (RA8P1 Cortex-M85 @ 1000 MHz)

set(KEEL_BOARD_TAG "titan_mini_m85")
set(KEEL_BOARD_LD_SRC "${KEEL_BOARD_DIR}/board.ld.S")
set(KEEL_BOARD_MODULE_NAMES "led" "dualcore" "lcd" "npu")

set(KEEL_MCU_PART "R7KA8P1KFLCAC")
set(KEEL_RA8P1_CORE "cm85")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/ra8p1/mcu.cmake")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/newlib_noheap.cmake")
include("${CMAKE_SOURCE_DIR}/bsp/boards/common/probe_rs_flash.cmake")

set(KEEL_BOARD_LD_INCLUDES
    "${KEEL_BOARD_DIR}"
    "${CMAKE_SOURCE_DIR}/bsp/boards/common"
    "${KEEL_CORTEX_M_COMMON_DIR}"
)

if(NOT KEEL_TARGET_DIAG STREQUAL "uart")
    message(FATAL_ERROR "titan_mini_cm85 expects KEEL_TARGET_DIAG='uart', got '${KEEL_TARGET_DIAG}'.")
endif()

set(KEEL_BOARD_LINK_LIBS keel_newlib_noheap)

add_library(keel_board OBJECT "${KEEL_BOARD_DIR}/board.c")
target_include_directories(keel_board PUBLIC "${KEEL_BOARD_DIR}")
target_link_libraries(keel_board
    PUBLIC
        keel_mcu
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)
