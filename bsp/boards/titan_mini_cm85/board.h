#ifndef BSP_BOARDS_TITAN_MINI_CM85_BOARD_H
#define BSP_BOARDS_TITAN_MINI_CM85_BOARD_H

#include "board_memmap.h"
#include "bsp/boards/common/titan_mini_pins.h"
#include "bsp/mcu/ra8p1/mcu_port.h"
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define BOARD_TAG "titan_mini_m85"

/** @brief Initialize on-board RGB LEDs: status (green) on, heartbeat (blue) and red off. */
KEEL_NODISCARD keel_err_t board_led_init(void);

/** @brief Toggle the heartbeat LED (blue on P110). */
void board_led_heartbeat_toggle(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARDS_TITAN_MINI_CM85_BOARD_H */
