/*
 * gate_system.c
 * Purpose: GPIO initialisation helper shared by all modules.
 *          Configures Port E (button inputs), Port F (obstacle input),
 *          and Port A (LED outputs).
 */

#include "gate_system.h"

/* =========================================================================
 * vGPIOInit
 * Called once from main() before the scheduler starts.
 * Enables peripheral clocks, unlocks PF0 if needed, configures directions,
 * and enables pull-ups on all active-LOW inputs.
 * ========================================================================= */
void vGPIOInit(void)
{
    /* ------------------------------------------------------------------
     * Enable GPIO peripheral clocks.
     * SysCtlPeripheralEnable + delay loop ensures clock is stable.
     * ------------------------------------------------------------------ */
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);

    /* Wait until both peripherals are ready */
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOE)) {}
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)) {}
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA)) {}

    /* ------------------------------------------------------------------
     * Port E  –  all six pins are inputs (buttons / limit switches).
     * PE0: Driver OPEN     PE1: Driver CLOSE
     * PE2: Security OPEN   PE3: Security CLOSE
     * PE4: Open Limit      PE5: Closed Limit
     * ------------------------------------------------------------------ */
    GPIOPinTypeGPIOInput(GPIO_PORT_E_BASE,
                         PIN_DRIVER_OPEN   |
                         PIN_DRIVER_CLOSE  |
                         PIN_SECURITY_OPEN |
                         PIN_SECURITY_CLOSE|
                         PIN_OPEN_LIMIT    |
                         PIN_CLOSED_LIMIT);

    /* Enable weak pull-ups so unpressed buttons read HIGH (active LOW) */
    GPIOPadConfigSet(GPIO_PORT_E_BASE,
                     PIN_DRIVER_OPEN   |
                     PIN_DRIVER_CLOSE  |
                     PIN_SECURITY_OPEN |
                     PIN_SECURITY_CLOSE|
                     PIN_OPEN_LIMIT    |
                     PIN_CLOSED_LIMIT,
                     GPIO_STRENGTH_2MA,
                     GPIO_PIN_TYPE_STD_WPU);

    /* ------------------------------------------------------------------
     * Port F  –  mixed direction.
     *
     * PF4 is the onboard SW1 (obstacle button) – input with pull-up.
     * PF4 is also a special pin on some revisions; no unlock needed for
     * PF4 (only PF0 is NMI-locked).
     *
     * PF3 (Green LED) and PF1 (Red LED) are outputs.
     * ------------------------------------------------------------------ */

    /* Input: obstacle button PF4 */
    GPIOPinTypeGPIOInput(GPIO_PORT_F_BASE, PIN_OBSTACLE);
    GPIOPadConfigSet(GPIO_PORT_F_BASE,
                     PIN_OBSTACLE,
                     GPIO_STRENGTH_2MA,
                     GPIO_PIN_TYPE_STD_WPU);

    /* Outputs: LEDs – start with both OFF */
    GPIOPinTypeGPIOOutput(GPIO_PORT_A_BASE, PIN_GREEN_LED | PIN_RED_LED);
    GPIOPinWrite(GPIO_PORT_A_BASE, PIN_GREEN_LED | PIN_RED_LED, 0);

}
