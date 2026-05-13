/*
 * gate_system.h
 * Purpose: Shared types, macros, and extern declarations for the Smart Parking
 *          Garage Gate System. All tasks include this header.
 */

#ifndef GATE_SYSTEM_H
#define GATE_SYSTEM_H

#include <stdint.h>
#include <stdbool.h>

/* FreeRTOS */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

/* TivaWare */
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/gpio.h"
#include "driverlib/sysctl.h"
#include "driverlib/interrupt.h"

/* =========================================================================
 * GPIO PIN MAPPING
 * All input buttons are active LOW with internal pull-ups enabled.
 * ========================================================================= */

/* --- Port E inputs --- */
#define GPIO_PORT_E_BASE        GPIO_PORTE_BASE
#define PIN_DRIVER_OPEN         GPIO_PIN_0   /* PE0 - Driver OPEN button   */
#define PIN_DRIVER_CLOSE        GPIO_PIN_1   /* PE1 - Driver CLOSE button  */
#define PIN_SECURITY_OPEN       GPIO_PIN_2   /* PE2 - Security OPEN button */
#define PIN_SECURITY_CLOSE      GPIO_PIN_3   /* PE3 - Security CLOSE button*/
#define PIN_OPEN_LIMIT          GPIO_PIN_4   /* PE4 - Open Limit switch    */
#define PIN_CLOSED_LIMIT        GPIO_PIN_5   /* PE5 - Closed Limit switch  */

/* --- Port F inputs --- */
#define GPIO_PORT_F_BASE        GPIO_PORTF_BASE
#define PIN_OBSTACLE            GPIO_PIN_4   /* PF4 - Obstacle (SW1)       */

/* --- Port F outputs --- */
#define PIN_GREEN_LED           GPIO_PIN_3   /* PF3 - Green LED (opening)  */
#define PIN_RED_LED             GPIO_PIN_1   /* PF1 - Red LED  (closing)   */

/* Port F lock/commit registers for PF0 (NMI pin) – not needed here but
 * kept for reference if the full onboard switch set is used.             */

/* =========================================================================
 * TASK PRIORITIES  (0 = idle, higher number = higher priority)
 * ========================================================================= */
#define PRIORITY_GATE_CONTROL_TASK  2
#define PRIORITY_LED_CONTROL_TASK   2
#define PRIORITY_INPUT_TASK         3
#define PRIORITY_SAFETY_TASK        4

/* Task stack sizes (in words) */
#define STACK_INPUT_TASK            256
#define STACK_GATE_CONTROL_TASK     512
#define STACK_LED_CONTROL_TASK      128
#define STACK_SAFETY_TASK           256

/* =========================================================================
 * TIMING CONSTANTS
 * ========================================================================= */
#define INPUT_POLL_PERIOD_MS        20   /* Input task poll interval        */
#define SAFETY_POLL_PERIOD_MS       10   /* Safety task poll interval       */
#define MANUAL_REPEAT_PERIOD_MS     50   /* Manual-hold re-send interval    */
#define AUTO_TAP_THRESHOLD_MS       300  /* < 300ms ? auto mode             */
#define REVERSING_DURATION_MS       500  /* Reverse for 500ms then stop     */
#define DEBOUNCE_COUNT              3    /* Consecutive reads required       */

/* =========================================================================
 * GATE STATE MACHINE
 * ========================================================================= */
typedef enum {
    GATE_IDLE_CLOSED,       /* Gate fully closed, at rest          */
    GATE_IDLE_OPEN,         /* Gate fully open, at rest            */
    GATE_OPENING,           /* Gate motor running – opening        */
    GATE_CLOSING,           /* Gate motor running – closing        */
    GATE_STOPPED_MIDWAY,    /* Gate stopped between limits         */
    GATE_REVERSING          /* Obstacle detected; reversing 500ms  */
} GateState_t;

/* =========================================================================
 * BUTTON / COMMAND EVENT ENUM
 * Sent from input_task ? gate_control_task via xButtonQueue.
 * ========================================================================= */
typedef enum {
    BTN_DRIVER_OPEN_PRESS,      /* Driver pressed OPEN (manual – start)   */
    BTN_DRIVER_OPEN_RELEASE,    /* Driver released OPEN (manual – stop)   */
    BTN_DRIVER_CLOSE_PRESS,     /* Driver pressed CLOSE (manual – start)  */
    BTN_DRIVER_CLOSE_RELEASE,   /* Driver released CLOSE (manual – stop)  */
    BTN_SECURITY_OPEN_PRESS,    /* Security pressed OPEN                  */
    BTN_SECURITY_OPEN_RELEASE,  /* Security released OPEN                 */
    BTN_SECURITY_CLOSE_PRESS,   /* Security pressed CLOSE                 */
    BTN_SECURITY_CLOSE_RELEASE, /* Security released CLOSE                */
    BTN_AUTO_OPEN,              /* Short tap ? auto open command          */
    BTN_AUTO_CLOSE,             /* Short tap ? auto close command         */
    CMD_CONFLICT_STOP           /* OPEN+CLOSE same panel ? safe stop      */
} ButtonEvent_t;

/* =========================================================================
 * INTER-TASK COMMUNICATION HANDLES (defined in main.c, extern here)
 * ========================================================================= */
extern QueueHandle_t     xButtonQueue;       /* ButtonEvent_t, depth 10   */
extern QueueHandle_t     xLEDQueue;          /* GateState_t,   depth  5   */

extern SemaphoreHandle_t xObstacleSemaphore;    /* Binary – obstacle hit  */
extern SemaphoreHandle_t xOpenLimitSemaphore;   /* Binary – open limit    */
extern SemaphoreHandle_t xClosedLimitSemaphore; /* Binary – closed limit  */

extern SemaphoreHandle_t xGateStateMutex;       /* Protects gateState     */

/* Shared gate state – read/written only under xGateStateMutex */
extern volatile GateState_t gateState;

/* =========================================================================
 * TASK FUNCTION PROTOTYPES
 * ========================================================================= */
void vInputTask(void *pvParameters);
void vGateControlTask(void *pvParameters);
void vLEDControlTask(void *pvParameters);
void vSafetyTask(void *pvParameters);

/* =========================================================================
 * HELPER: GPIO initialisation (called from main.c)
 * ========================================================================= */
void vGPIOInit(void);

#endif /* GATE_SYSTEM_H */
