/*
 * tasks/led_control_task.c
 * Purpose: Medium-priority task (priority 2) that drives PF3 (Green LED)
 *          and PF1 (Red LED) based on GateState_t commands received from
 *          gate_control_task via xLEDQueue.
 *
 *          LED mapping (spec LED Control Task):
 *            GATE_OPENING        → Green ON,  Red OFF
 *            GATE_CLOSING        → Red ON,    Green OFF
 *            GATE_REVERSING      → Green ON,  Red OFF
 *            GATE_IDLE_OPEN      → both OFF
 *            GATE_IDLE_CLOSED    → both OFF
 *            GATE_STOPPED_MIDWAY → both OFF
 *
 */

#include "../gate_system.h"

/* =========================================================================
 * vLEDControlTask
 * ========================================================================= */
void vLEDControlTask(void *pvParameters)
{
    (void)pvParameters;

    GateState_t eCmd;

    for (;;)
    {
        /* Block until gate_control_task sends an LED update command.
         * portMAX_DELAY ensures no busy-waiting.                           */
        xQueueReceive(xLEDQueue, &eCmd, portMAX_DELAY);

        switch (eCmd)
        {
            case GATE_OPENING:
            case GATE_REVERSING:
                /* Green ON, Red OFF – gate moving toward open position */
                GPIOPinWrite(GPIO_PORT_A_BASE,
                             PIN_GREEN_LED | PIN_RED_LED,
                             PIN_GREEN_LED);
                break;

            case GATE_CLOSING:
                /* Red ON, Green OFF – gate moving toward closed position */
                GPIOPinWrite(GPIO_PORT_A_BASE,
                             PIN_GREEN_LED | PIN_RED_LED,
                             PIN_RED_LED);
                break;

            case GATE_IDLE_OPEN:
            case GATE_IDLE_CLOSED:
            case GATE_STOPPED_MIDWAY:
            default:
                /* Both LEDs OFF – gate at rest or stopped mid-travel */
                GPIOPinWrite(GPIO_PORT_A_BASE,
                             PIN_GREEN_LED | PIN_RED_LED,
                             0U);
                break;
        }
    }
}
