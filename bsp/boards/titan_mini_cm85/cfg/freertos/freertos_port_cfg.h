#ifndef BSP_BOARDS_TITAN_MINI_CM85_CFG_FREERTOS_PORT_CFG_H
#define BSP_BOARDS_TITAN_MINI_CM85_CFG_FREERTOS_PORT_CFG_H

/* clang-format off */
/* Reason: FreeRTOS ARM_CM85_NTZ port configuration macros */
#define configENABLE_FPU                            1
#define configENABLE_MVE                            0
#define configENABLE_MPU                            0
#define configENABLE_TRUSTZONE                      0
#define configENABLE_PAC                            0
#define configENABLE_BTI                            0
#define configRUN_FREERTOS_SECURE_ONLY              1

#define configPRIO_BITS                             4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY     15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY \
    (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define configMINIMAL_STACK_SIZE                    ((unsigned short)256)

#define vPortSVCHandler                             SVC_Handler
#define xPortPendSVHandler                          PendSV_Handler
#define xPortSysTickHandler                         SysTick_Handler
/* clang-format on */

#endif /* BSP_BOARDS_TITAN_MINI_CM85_CFG_FREERTOS_PORT_CFG_H */
