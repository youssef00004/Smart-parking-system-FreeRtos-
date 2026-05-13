/*
 * main.c
 * Purpose: Entry point for the Smart Parking Garage Gate System.
 *          Initialises hardware at 80 MHz, creates all FreeRTOS IPC objects
 *          and tasks, then starts the preemptive scheduler.
 */

#include "gate_system.h"

/* =========================================================================
 * GLOBAL RTOS HANDLES  (declared extern in gate_system.h)
 * ========================================================================= */
QueueHandle_t     xButtonQueue;            /* ButtonEvent_t, depth 10        */
QueueHandle_t     xLEDQueue;               /* GateState_t,   depth  5        */

SemaphoreHandle_t xObstacleSemaphore;      /* Binary – obstacle detected     */
SemaphoreHandle_t xOpenLimitSemaphore;     /* Binary – open limit reached    */
SemaphoreHandle_t xClosedLimitSemaphore;   /* Binary – closed limit reached  */

SemaphoreHandle_t xGateStateMutex;         /* Mutex  – protects gateState    */

/* Shared gate state – ALL accesses must hold xGateStateMutex */
volatile GateState_t gateState;

/* =========================================================================
 * main
 * ========================================================================= */
int main(void)
{
    /* ------------------------------------------------------------------
     * 1. System clock: 80 MHz via PLL from 16 MHz on-board crystal.
     *    SYSDIV_2_5 → 400 MHz PLL / 2.5 = 80 MHz.
     * ------------------------------------------------------------------ */
    SysCtlClockSet(SYSCTL_SYSDIV_2_5 |
                   SYSCTL_USE_PLL    |
                   SYSCTL_OSC_MAIN   |
                   SYSCTL_XTAL_16MHZ);

    /* ------------------------------------------------------------------
     * 2. Configure all GPIO pins.
     *    Port E: button inputs with pull-ups.
     *    Port F: LED outputs + obstacle input with pull-up.
     * ------------------------------------------------------------------ */
    vGPIOInit();

    /* ------------------------------------------------------------------
     * 3. Create queues.
     *    xButtonQueue  – input_task  → gate_control_task
     *    xLEDQueue     – gate_control_task → led_control_task
     * ------------------------------------------------------------------ */
    xButtonQueue = xQueueCreate(10, sizeof(ButtonEvent_t));
    configASSERT(xButtonQueue != NULL);

    xLEDQueue    = xQueueCreate(5,  sizeof(GateState_t));
    configASSERT(xLEDQueue != NULL);

    /* ------------------------------------------------------------------
     * 4. Create binary semaphores.
     *    xObstacleSemaphore    – safety_task gives when obstacle seen
     *    xOpenLimitSemaphore   – safety_task gives when open limit hit
     *    xClosedLimitSemaphore – safety_task gives when closed limit hit
     * ------------------------------------------------------------------ */
    xObstacleSemaphore    = xSemaphoreCreateBinary();
    configASSERT(xObstacleSemaphore != NULL);

    xOpenLimitSemaphore   = xSemaphoreCreateBinary();
    configASSERT(xOpenLimitSemaphore != NULL);

    xClosedLimitSemaphore = xSemaphoreCreateBinary();
    configASSERT(xClosedLimitSemaphore != NULL);

    /* ------------------------------------------------------------------
     * 5. Create mutex protecting shared gateState variable.
     * ------------------------------------------------------------------ */
    xGateStateMutex = xSemaphoreCreateMutex();
    configASSERT(xGateStateMutex != NULL);

    /* ------------------------------------------------------------------
     * 6. Initialise shared gate state to IDLE_CLOSED (gate is shut).
     * ------------------------------------------------------------------ */
    gateState = GATE_IDLE_CLOSED;

    /* ------------------------------------------------------------------
     * 7. Create tasks.
     *    Priority hierarchy (highest → lowest):
     *      4 – Safety_Task    : immediate obstacle + limit response
     *      3 – Input_Task     : debounce, mode detection, event queuing
     *      2 – GateControl    : FSM dispatcher
     *      2 – LED_Task       : LED output mirrors FSM state
     * ------------------------------------------------------------------ */
    BaseType_t xRet;

    xRet = xTaskCreate(vSafetyTask,
                       "Safety",
                       STACK_SAFETY_TASK,
                       NULL,
                       PRIORITY_SAFETY_TASK,
                       NULL);
    configASSERT(xRet == pdPASS);

    xRet = xTaskCreate(vInputTask,
                       "Input",
                       STACK_INPUT_TASK,
                       NULL,
                       PRIORITY_INPUT_TASK,
                       NULL);
    configASSERT(xRet == pdPASS);

    xRet = xTaskCreate(vGateControlTask,
                       "GateCtrl",
                       STACK_GATE_CONTROL_TASK,
                       NULL,
                       PRIORITY_GATE_CONTROL_TASK,
                       NULL);
    configASSERT(xRet == pdPASS);

    xRet = xTaskCreate(vLEDControlTask,
                       "LED",
                       STACK_LED_CONTROL_TASK,
                       NULL,
                       PRIORITY_LED_CONTROL_TASK,
                       NULL);
    configASSERT(xRet == pdPASS);

    /* ------------------------------------------------------------------
     * 8. Start the FreeRTOS preemptive scheduler.
     * ------------------------------------------------------------------ */
    vTaskStartScheduler();

    /* Should never reach here */
    for (;;) {}

    return 0;
}
