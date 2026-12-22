if(NOT DEFINED KEEL_MCU_PART OR "${KEEL_MCU_PART}" STREQUAL "")
    set(KEEL_MCU_PART "R7KA8P1KFLCAC")
endif()

if(NOT DEFINED KEEL_RA8P1_CORE OR "${KEEL_RA8P1_CORE}" STREQUAL "")
    set(KEEL_RA8P1_CORE "cm85")
endif()

if(KEEL_RA8P1_CORE STREQUAL "cm85")
    set(_ra8p1_cpu_flag "-mcpu=cortex-m85")
    set(_ra8p1_core_id 0)
    set(_ra8p1_freertos_port "ARM_CM85_NTZ")
    set(_ra8p1_freertos_dir
        "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/GCC/ARM_CM85_NTZ/non_secure"
    )
elseif(KEEL_RA8P1_CORE STREQUAL "cm33")
    set(_ra8p1_cpu_flag "-mcpu=cortex-m33")
    set(_ra8p1_core_id 1)
    set(_ra8p1_freertos_port "ARM_CM33_NTZ")
    set(_ra8p1_freertos_dir
        "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/GCC/ARM_CM33_NTZ/non_secure"
    )
else()
    message(FATAL_ERROR "Unsupported KEEL_RA8P1_CORE='${KEEL_RA8P1_CORE}' (expected cm85 or cm33).")
endif()

# Pure ISA/ABI/section flags (zero vendor/SDK/RTOS macros).
if(NOT TARGET keel_arch_flags)
    add_library(keel_arch_flags INTERFACE)
    target_compile_options(keel_arch_flags INTERFACE
        ${_ra8p1_cpu_flag}
        -mthumb
        -mfpu=fpv5-sp-d16
        -mfloat-abi=hard
        -ffunction-sections
        -fdata-sections
        -g3
    )
    target_link_options(keel_arch_flags INTERFACE
        ${_ra8p1_cpu_flag}
        -mthumb
        -mfpu=fpv5-sp-d16
        -mfloat-abi=hard
        --specs=nano.specs
        -Wl,--gc-sections
        -Wl,--fatal-warnings
        -Wl,--print-memory-usage
        -Wl,--build-id=sha1
    )
    target_link_libraries(keel_arch_flags INTERFACE keel_repro_flags)
endif()

set(RA8P1_SDK_DIR "${CMAKE_SOURCE_DIR}/third_party/sdk-bsp-ra8p1-titan-mini/FSPConfiguration/ra")
set(RA8P1_FSP_DIR "${RA8P1_SDK_DIR}/fsp")
set(RA8P1_CMSIS_DIR "${RA8P1_SDK_DIR}/arm/CMSIS_6/CMSIS/Core/Include")

if(NOT EXISTS "${RA8P1_FSP_DIR}/inc/api/bsp_api.h")
    message(FATAL_ERROR "RA8P1 FSP not found at ${RA8P1_FSP_DIR}")
endif()

set(_ra8p1_sdk_srcs
    ${RA8P1_FSP_DIR}/src/bsp/cmsis/Device/RENESAS/Source/system.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_clocks.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_common.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_delay.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_io.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_irq.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/all/bsp_register_protection.c
    ${RA8P1_FSP_DIR}/src/bsp/mcu/ra8p1/bsp_linker.c
    ${RA8P1_FSP_DIR}/src/r_ioport/r_ioport.c
    ${RA8P1_FSP_DIR}/src/r_sci_b_uart/r_sci_b_uart.c
)
if(KEEL_RA8P1_CORE STREQUAL "cm85")
    list(APPEND _ra8p1_sdk_srcs ${RA8P1_FSP_DIR}/src/r_wdt/r_wdt.c)
endif()

add_library(ra8p1_sdk STATIC ${_ra8p1_sdk_srcs})

target_compile_definitions(ra8p1_sdk
    PUBLIC
        _RA_CORE=${_ra8p1_core_id}
        BSP_BOOTLOADED_APPLICATION=1
)

# Board provides cfg/sdk/ (bsp_cfg.h, bsp_clock_cfg.h, bsp_pin_cfg.h, vector_data.h)
# ahead of MCU defaults in fsp_defaults/ so boards override cleanly without editing third_party/.
if(DEFINED KEEL_BOARD_DIR AND EXISTS "${KEEL_BOARD_DIR}/cfg/sdk")
    target_include_directories(ra8p1_sdk
        PUBLIC
            ${KEEL_BOARD_DIR}/cfg/sdk
            ${CMAKE_SOURCE_DIR}
    )
endif()

target_include_directories(ra8p1_sdk
    SYSTEM PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/fsp_defaults
        ${RA8P1_CMSIS_DIR}
        ${RA8P1_FSP_DIR}/inc
        ${RA8P1_FSP_DIR}/inc/api
        ${RA8P1_FSP_DIR}/inc/instances
        ${RA8P1_FSP_DIR}/src/bsp/cmsis/Device/RENESAS/Include
        ${RA8P1_FSP_DIR}/src/bsp/mcu/all
        ${RA8P1_FSP_DIR}/src/bsp/mcu/ra8p1
)

target_compile_options(ra8p1_sdk PRIVATE -w)
target_link_libraries(ra8p1_sdk PRIVATE keel_arch_flags)

# Plug matching FreeRTOS Non-TrustZone port via freertos.cmake extension hook.
set(KEEL_FREERTOS_PORT "${_ra8p1_freertos_port}")
set(KEEL_FREERTOS_PORT_SRCS
    "${_ra8p1_freertos_dir}/port.c"
    "${_ra8p1_freertos_dir}/portasm.c"
)
set(KEEL_FREERTOS_PORT_INC "${_ra8p1_freertos_dir}")

include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/cortex_m.cmake")

add_library(keel_mcu OBJECT
    ${CMAKE_CURRENT_LIST_DIR}/startup.c
    ${CMAKE_CURRENT_LIST_DIR}/clock.c
    ${CMAKE_CURRENT_LIST_DIR}/reset.c
    ${CMAKE_CURRENT_LIST_DIR}/wdt.c
    ${CMAKE_CURRENT_LIST_DIR}/uart.c
)

keel_mcu_add_cortex_m(CMSIS_HEADER "bsp_api.h")

target_include_directories(keel_mcu
    PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(keel_mcu
    PUBLIC
        ra8p1_sdk
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)
