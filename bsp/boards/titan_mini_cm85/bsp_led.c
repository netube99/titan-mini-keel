#include "bsp/boards/common/titan_mini_pins.h"
#include "bsp/bsp_titan_mini.h"
#include "bsp_api.h"
#include "core/err.h"
#include "mcu_port.h"

#include <stdbool.h>

keel_err_t bsp_led_init(void)
{
    if ((ra8p1_pin_cfg(TITAN_LED_R_PIN, TITAN_LED_PIN_CFG) != KEEL_OK) ||
        (ra8p1_pin_cfg(TITAN_LED_G_PIN, TITAN_LED_PIN_CFG) != KEEL_OK) ||
        (ra8p1_pin_cfg(TITAN_LED_B_PIN, TITAN_LED_PIN_CFG) != KEEL_OK))
    {
        return KEEL_ERR_FAIL;
    }
    bsp_led_set(false, false, false);
    return KEEL_OK;
}

void bsp_led_set(bool red, bool green, bool blue)
{
    /* Active-low RGB LEDs on Titan Board Mini. */
    (void)ra8p1_pin_write(TITAN_LED_R_PIN, red ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
    (void)ra8p1_pin_write(TITAN_LED_G_PIN, green ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
    (void)ra8p1_pin_write(TITAN_LED_B_PIN, blue ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH);
}
