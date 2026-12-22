# Titan Board Mini CPU1 (RA8P1 Cortex-M33 @ 250 MHz): secondary core board definition.

set(KEEL_BOARD_TAG "titan_mini_m33")
set(KEEL_BOARD_LD_SRC "${KEEL_BOARD_DIR}/board.ld.S")
# Optional board-module whitelist: targets opt in via KEEL_TARGET_BOARD_MODULES (bsp_<mod>.c).
set(KEEL_BOARD_MODULE_NAMES "ipc")

set(KEEL_MCU_PART "R7KA8P1KFLCAC")
set(KEEL_RA8P1_CORE "cm33")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/ra8p1/mcu.cmake")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/newlib_noheap.cmake")

set(KEEL_BOARD_LD_INCLUDES
    "${KEEL_BOARD_DIR}"
    "${CMAKE_SOURCE_DIR}/bsp/boards/common"
    "${KEEL_CORTEX_M_COMMON_DIR}"
)
set(KEEL_BOARD_LD_DEPS
    "${CMAKE_SOURCE_DIR}/bsp/boards/common/titan_mini_memmap.h"
    "${KEEL_BOARD_DIR}/board_memmap.h"
    "${KEEL_BOARD_DIR}/extra_sections.ld.inc"
    "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_sections.ld.inc"
)

set(BOARD_DIAG_USE_UART 0)
set(BOARD_DIAG_USE_RTT 0)
set(BOARD_DIAG_LIBS "")
if(KEEL_TARGET_DIAG STREQUAL "uart" OR KEEL_TARGET_DIAG STREQUAL "both")
    set(BOARD_DIAG_USE_UART 1)
endif()
if(KEEL_TARGET_DIAG STREQUAL "rtt" OR KEEL_TARGET_DIAG STREQUAL "both")
    set(BOARD_DIAG_USE_RTT 1)
    include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/segger_rtt.cmake")
    list(APPEND BOARD_DIAG_LIBS keel_segger_rtt)
endif()

set(BOARD_RTOS_LIBS "")
if(KEEL_TARGET_RUNTIME STREQUAL "freertos")
    # KEEL_FREERTOS_PORT_SRCS/INC (ARM_CM33_NTZ) supplied by bsp/mcu/ra8p1/mcu.cmake.
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    list(APPEND BOARD_RTOS_LIBS keel_rtos)
endif()

set(KEEL_BOARD_LINK_LIBS
    keel_newlib_noheap
    ${BOARD_DIAG_LIBS}
    ${BOARD_RTOS_LIBS}
)

add_library(keel_board OBJECT
    ${KEEL_BOARD_DIR}/board.c
)

target_compile_definitions(keel_board
    PRIVATE
        BOARD_DIAG_USE_UART=${BOARD_DIAG_USE_UART}
        BOARD_DIAG_USE_RTT=${BOARD_DIAG_USE_RTT}
)

target_include_directories(keel_board
    PUBLIC
        ${KEEL_BOARD_DIR}
    PRIVATE
        ${KEEL_BOARD_DIR}/cfg
)

target_link_libraries(keel_board
    PUBLIC
        keel_mcu
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
        ${BOARD_DIAG_LIBS}
        ${BOARD_RTOS_LIBS}
)
