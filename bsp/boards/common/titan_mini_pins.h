#ifndef BSP_BOARDS_COMMON_TITAN_MINI_PINS_H
#define BSP_BOARDS_COMMON_TITAN_MINI_PINS_H

/* Titan Board Mini (RA8P1) physical pinout & per-core peripheral ownership SSOT.
 *
 * Ownership contract (enforced by design to prevent lockless multi-core peripheral races):
 *   - CPU0 (Cortex-M85): Clock tree, WDT, SCI1 console, RGB LED (P108/P109/P110)
 *   - CPU1 (Cortex-M33): SCI2 diagnostic UART (P801/P802, optional), worker peripherals
 */

/* CPU0 Diagnostic UART: SCI1 (TXD1 = P707, RXD1 = P706) */
#define TITAN_CM85_DIAG_UART_CH 1u
#define TITAN_CM85_DIAG_TX_PIN BSP_IO_PORT_07_PIN_07
#define TITAN_CM85_DIAG_RX_PIN BSP_IO_PORT_07_PIN_06
#define TITAN_CM85_DIAG_PIN_CFG \
    ((uint32_t)IOPORT_CFG_PERIPHERAL_PIN | (uint32_t)IOPORT_PERIPHERAL_SCI1_3_5_7_9)

/* CPU1 Diagnostic UART: SCI2 (TXD2 = P801, RXD2 = P802) */
#define TITAN_CM33_DIAG_UART_CH 2u
#define TITAN_CM33_DIAG_TX_PIN BSP_IO_PORT_08_PIN_01
#define TITAN_CM33_DIAG_RX_PIN BSP_IO_PORT_08_PIN_02
#define TITAN_CM33_DIAG_PIN_CFG \
    ((uint32_t)IOPORT_CFG_PERIPHERAL_PIN | (uint32_t)IOPORT_PERIPHERAL_SCI0_2_4_6_8)

#define TITAN_DIAG_BAUDRATE 115200u

/* CPU0 On-board RGB LED (active low): R = P109, G = P108, B = P110 */
#define TITAN_LED_R_PIN BSP_IO_PORT_01_PIN_09
#define TITAN_LED_G_PIN BSP_IO_PORT_01_PIN_08
#define TITAN_LED_B_PIN BSP_IO_PORT_01_PIN_10
#define TITAN_LED_ACTIVE_LOW true

#endif /* BSP_BOARDS_COMMON_TITAN_MINI_PINS_H */
