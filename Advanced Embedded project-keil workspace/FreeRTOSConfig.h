/*
 * FreeRTOSConfig.h
 * Purpose: FreeRTOS kernel configuration for TM4C123GH6PM at 80 MHz.
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* =========================================================================
 * SCHEDULER BEHAVIOUR
 * ========================================================================= */
#define configUSE_PREEMPTION                    1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE                 0
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_MALLOC_FAILED_HOOK            0
#define configUSE_DAEMON_TASK_STARTUP_HOOK      0

/* =========================================================================
 * CLOCK / TICK
 * ========================================================================= */
#define configCPU_CLOCK_HZ                      ( ( unsigned long ) 80000000 )
#define configTICK_RATE_HZ                      ( ( TickType_t ) 1000 )
#define configUSE_16_BIT_TICKS    0

/* =========================================================================
 * TASK / PRIORITY LIMITS
 * ========================================================================= */
#define configMAX_PRIORITIES                    5
#define configMINIMAL_STACK_SIZE                ( ( unsigned short ) 128 )
#define configMAX_TASK_NAME_LEN                 16
#define configIDLE_SHOULD_YIELD                 1

/* =========================================================================
 * MEMORY
 * ========================================================================= */
#define configSUPPORT_STATIC_ALLOCATION         0
#define configSUPPORT_DYNAMIC_ALLOCATION        1
#define configTOTAL_HEAP_SIZE                   ( ( size_t ) ( 16384 ) )
#define configAPPLICATION_ALLOCATED_HEAP        0

/* =========================================================================
 * SYNCHRONISATION PRIMITIVES
 * ========================================================================= */
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             0
#define configUSE_COUNTING_SEMAPHORES           0
#define configUSE_QUEUE_SETS                    0
#define configQUEUE_REGISTRY_SIZE               0

/* =========================================================================
 * TIMERS
 * ========================================================================= */
#define configUSE_TIMERS                        0
#define configTIMER_TASK_PRIORITY               ( configMAX_PRIORITIES - 1 )
#define configTIMER_QUEUE_LENGTH                10
#define configTIMER_TASK_STACK_DEPTH            configMINIMAL_STACK_SIZE

/* =========================================================================
 * DEBUGGING / TRACE
 * ========================================================================= */
#define configCHECK_FOR_STACK_OVERFLOW          0
#define configUSE_TRACE_FACILITY                0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0
#define configGENERATE_RUN_TIME_STATS           0

/* =========================================================================
 * CORTEX-M INTERRUPT PRIORITIES
 * The lowest interrupt priority that FreeRTOS API calls may be made from.
 * Must be numerically >= configMAX_SYSCALL_INTERRUPT_PRIORITY.
 * ========================================================================= */
#define configKERNEL_INTERRUPT_PRIORITY         ( 7 << 5 )   /* 0xE0 */
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    ( 5 << 5 )   /* 0xA0 */

/* =========================================================================
 * INCLUDE / EXCLUDE OPTIONAL API FUNCTIONS
 * ========================================================================= */
#define INCLUDE_vTaskPrioritySet                0
#define INCLUDE_uxTaskPriorityGet               0
#define INCLUDE_vTaskDelete                     0
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_xResumeFromISR                  0
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          0
#define INCLUDE_xTaskGetCurrentTaskHandle       0
#define INCLUDE_uxTaskGetStackHighWaterMark     0
#define INCLUDE_xTaskGetIdleTaskHandle          0
#define INCLUDE_eTaskGetState                   0
#define INCLUDE_xEventGroupSetBitFromISR        0
#define INCLUDE_xTimerPendFunctionCall          0
#define INCLUDE_xTaskAbortDelay                 0
#define INCLUDE_xTaskGetHandle                  0
#define INCLUDE_xTaskResumeFromISR              0
#define INCLUDE_xTaskGetTickCount               1


/* =========================================================================
 * INTERRUPT HANDLER NAME REDIRECTS
 * The startup file exports SVC_Handler / PendSV_Handler / SysTick_Handler
 * as [WEAK] symbols and places them in the vector table.  These macros make
 * the FreeRTOS port compile its handlers under those same names so the linker
 * replaces the weak stubs with the real FreeRTOS implementations.
 * ========================================================================= */
#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

/* =========================================================================
 * ASSERT
 * ========================================================================= */
#define configASSERT( x ) \
    if( ( x ) == 0 ) { taskDISABLE_INTERRUPTS(); for( ;; ); }

#endif /* FREERTOS_CONFIG_H */
