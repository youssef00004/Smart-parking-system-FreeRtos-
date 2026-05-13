/*
 * tasks/safety_task.c
 * Purpose: Highest-priority task (priority 4) that polls the obstacle button
 *          (PF4 / SW1) every 10 ms and monitors the limit switch buttons on
 *          Port E.  When an obstacle is detected during CLOSING it immediately
 *          gives xObstacleSemaphore so gate_control_task can trigger the
 *          REVERSING sequence.  Limit button activations are signalled via
 *          xOpenLimitSemaphore and xClosedLimitSemaphore.
 *
 */

#include "../gate_system.h"

/* =========================================================================
 * vSafetyTask
 * ========================================================================= */
void vSafetyTask(void *pvParameters)
{
    (void)pvParameters;

    /* Previous raw pin values for edge detection (falling edge = button press) */
    static uint8_t ucObstaclePrev    = 0U;
    static uint8_t ucOpenLimitPrev   = 0U;
    static uint8_t ucClosedLimitPrev = 0U;

    uint8_t     ucObstacleNow;
    uint8_t     ucOpenLimitNow;
    uint8_t     ucClosedLimitNow;
    GateState_t eCurrentState;

    TickType_t xLastWake = xTaskGetTickCount();

    for (;;)
    {
        /* Poll every 10 ms (spec requirement for safety task) */
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(SAFETY_POLL_PERIOD_MS));

        /* ----------------------------------------------------------------
         * Read current pin levels (active LOW → 0 means pressed → mapped
         * to 1 here so ucXxxNow == 1 means "button currently pressed").
         * ---------------------------------------------------------------- */
        ucObstacleNow    = (GPIOPinRead(GPIO_PORT_F_BASE, PIN_OBSTACLE)
                            == 0) ? 1U : 0U;

        ucOpenLimitNow   = (GPIOPinRead(GPIO_PORT_E_BASE, PIN_OPEN_LIMIT)
                            == 0) ? 1U : 0U;

        ucClosedLimitNow = (GPIOPinRead(GPIO_PORT_E_BASE, PIN_CLOSED_LIMIT)
                            == 0) ? 1U : 0U;

        /* ----------------------------------------------------------------
         * Obstacle button: falling edge only.
         * ---------------------------------------------------------------- */
        if (ucObstacleNow && !ucObstaclePrev)
        {
            /* Read shared state under mutex */
            xSemaphoreTake(xGateStateMutex, portMAX_DELAY);
            eCurrentState = gateState;
            xSemaphoreGive(xGateStateMutex);

            if (eCurrentState == GATE_CLOSING)
            {
                /* Signal gate_control_task to start REVERSING sequence */
                xSemaphoreGive(xObstacleSemaphore);
            }
            /* TC-09: obstacle during OPENING  → ignored (no semaphore)   */
            /* Obstacle during REVERSING       → gate already reversing;
             *                                   no additional action      */
        }

        /* ----------------------------------------------------------------
         * Open Limit button: falling edge.
         * Signals gate_control_task that the gate has fully opened.
         * ---------------------------------------------------------------- */
        if (ucOpenLimitNow && !ucOpenLimitPrev)
        {
            xSemaphoreGive(xOpenLimitSemaphore);   /* TC-10, TC-21 */
        }

        /* ----------------------------------------------------------------
         * Closed Limit button: falling edge.
         * Signals gate_control_task that the gate has fully closed.
         * ---------------------------------------------------------------- */
        if (ucClosedLimitNow && !ucClosedLimitPrev)
        {
            xSemaphoreGive(xClosedLimitSemaphore); /* TC-11, TC-21 */
        }

        /* Save current readings for next cycle edge detection */
        ucObstaclePrev    = ucObstacleNow;
        ucOpenLimitPrev   = ucOpenLimitNow;
        ucClosedLimitPrev = ucClosedLimitNow;
    }
}
