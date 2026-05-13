/*
 * tasks/input_task.c
 * Purpose: Reads and debounces all seven input buttons every 20 ms.
 *          Classifies each event as a manual press/release or a one-touch
 *          auto command and posts ButtonEvent_t items to xButtonQueue.
 *
 *          Mode detection (per spec):
 *            • While held   → sends MANUAL_OPEN / MANUAL_CLOSE every 50 ms
 *              (implemented as repeated BTN_DRIVER_OPEN_PRESS etc. events;
 *               gate_control_task re-asserts the moving state each cycle)
 *            • On release, if held < 300 ms → sends BTN_AUTO_OPEN / BTN_AUTO_CLOSE
 *            • On release, if held ≥ 300 ms → sends the corresponding RELEASE
 *              event so gate_control_task transitions to STOPPED_MIDWAY
 *
 */

#include "../gate_system.h"

/* =========================================================================
 * Button descriptor: maps a logical button ID to its physical GPIO pin.
 * ========================================================================= */
typedef struct {
    uint32_t    ulPortBase;
    uint8_t     ucPinMask;
} BtnHW_t;

/* Order must match the logical grouping used when building events below.
 * Index 0 = Driver OPEN, 1 = Driver CLOSE, 2 = Security OPEN,
 * 3 = Security CLOSE.  Limit and obstacle buttons are handled separately
 * by safety_task; they are not processed here.                             */
#define NUM_CTRL_BUTTONS  4U

static const BtnHW_t s_aButtons[NUM_CTRL_BUTTONS] = {
    { GPIO_PORT_E_BASE, PIN_DRIVER_OPEN    },   /* 0 – Driver OPEN     */
    { GPIO_PORT_E_BASE, PIN_DRIVER_CLOSE   },   /* 1 – Driver CLOSE    */
    { GPIO_PORT_E_BASE, PIN_SECURITY_OPEN  },   /* 2 – Security OPEN   */
    { GPIO_PORT_E_BASE, PIN_SECURITY_CLOSE },   /* 3 – Security CLOSE  */
};

/* Press and release event pairs for each logical button (same index order) */
static const ButtonEvent_t s_aPressEvent[NUM_CTRL_BUTTONS] = {
    BTN_DRIVER_OPEN_PRESS,
    BTN_DRIVER_CLOSE_PRESS,
    BTN_SECURITY_OPEN_PRESS,
    BTN_SECURITY_CLOSE_PRESS,
};

static const ButtonEvent_t s_aReleaseEvent[NUM_CTRL_BUTTONS] = {
    BTN_DRIVER_OPEN_RELEASE,
    BTN_DRIVER_CLOSE_RELEASE,
    BTN_SECURITY_OPEN_RELEASE,
    BTN_SECURITY_CLOSE_RELEASE,
};

/* AUTO equivalents (open or close) for each button index */
static const ButtonEvent_t s_aAutoEvent[NUM_CTRL_BUTTONS] = {
    BTN_AUTO_OPEN,    /* Driver OPEN   → auto open  */
    BTN_AUTO_CLOSE,   /* Driver CLOSE  → auto close */
    BTN_AUTO_OPEN,    /* Security OPEN → auto open  */
    BTN_AUTO_CLOSE,   /* Security CLOSE→ auto close */
};

/* =========================================================================
 * Inline helper: read a single button (active LOW → returns 1 when pressed)
 * ========================================================================= */
static inline uint8_t prvReadButton(const BtnHW_t *pBtn)
{
    return (GPIOPinRead(pBtn->ulPortBase, pBtn->ucPinMask) == 0) ? 1U : 0U;
}

/* =========================================================================
 * vInputTask
 * ========================================================================= */
void vInputTask(void *pvParameters)
{
    (void)pvParameters;

    /* --- Per-button state ------------------------------------------------ */
    static uint8_t    ucDebounceCount[NUM_CTRL_BUTTONS] = {0};
    static uint8_t    ucDebouncedState[NUM_CTRL_BUTTONS]= {0}; /* 1=pressed  */
    static uint8_t    ucRawPrev[NUM_CTRL_BUTTONS]       = {0};
    static uint8_t    ucHeld[NUM_CTRL_BUTTONS]          = {0}; /* currently held */
    static TickType_t xPressTime[NUM_CTRL_BUTTONS]      = {0};
    static TickType_t xLastRepeat[NUM_CTRL_BUTTONS]     = {0};

    TickType_t xLastWake = xTaskGetTickCount();
    uint8_t    i;
    uint8_t    ucRaw;
    ButtonEvent_t xEvent;
    TickType_t xNow;

    for (;;)
    {
        /* Block until the next 20 ms poll window */
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(INPUT_POLL_PERIOD_MS));

        xNow = xTaskGetTickCount();

        /* ------------------------------------------------------------------
         * Process each control button
         * ------------------------------------------------------------------ */
        for (i = 0U; i < NUM_CTRL_BUTTONS; i++)
        {
            ucRaw = prvReadButton(&s_aButtons[i]);

            /* ---- Debounce: 3 consecutive identical readings required ----- */
            if (ucRaw == ucRawPrev[i])
            {
                if (ucDebounceCount[i] < DEBOUNCE_COUNT)
                    ucDebounceCount[i]++;
            }
            else
            {
                ucDebounceCount[i] = 0U;
            }
            ucRawPrev[i] = ucRaw;

            /* Only act when debounce count is satisfied */
            if (ucDebounceCount[i] < DEBOUNCE_COUNT)
                continue;

            if (ucRaw && !ucHeld[i])
            {
                /* ---- Falling edge: button just pressed ------------------- */
                ucHeld[i]       = 1U;
                xPressTime[i]   = xNow;
                xLastRepeat[i]  = xNow;

                /* Send PRESS event so gate_control_task starts motion */
                xEvent = s_aPressEvent[i];
                xQueueSend(xButtonQueue, &xEvent, 0U); /* non-blocking */
            }
            else if (!ucRaw && ucHeld[i])
            {
                /* ---- Rising edge: button released ------------------------ */
                ucHeld[i] = 0U;

                TickType_t xHeldFor = xNow - xPressTime[i];

                if (xHeldFor < pdMS_TO_TICKS(AUTO_TAP_THRESHOLD_MS))
                {
                    /* Short tap (<300 ms) → one-touch auto command */
                    xEvent = s_aAutoEvent[i];
                    xQueueSend(xButtonQueue, &xEvent, 0U);
                }
                else
                {
                    /* Long hold (≥300 ms) → manual mode; gate was already
                     * moving. Release event tells gate_control_task to stop. */
                    xEvent = s_aReleaseEvent[i];
                    xQueueSend(xButtonQueue, &xEvent, 0U);
                }
            }
            else if (ucRaw && ucHeld[i])
            {
                /* ---- Still held: re-send PRESS every 50 ms (manual mode) -
                 * gate_control_task treats repeated PRESS events while in
                 * OPENING/CLOSING as a keep-alive; it only stops on RELEASE. */
                if ((xNow - xLastRepeat[i]) >= pdMS_TO_TICKS(MANUAL_REPEAT_PERIOD_MS))
                {
                    xLastRepeat[i] = xNow;
                    xEvent = s_aPressEvent[i];
                    xQueueSend(xButtonQueue, &xEvent, 0U);
                }
            }
        }

        /* ------------------------------------------------------------------
         * Conflict detection: OPEN + CLOSE pressed on the SAME panel.
         * Driver conflict:   Driver OPEN (idx 0) AND Driver CLOSE (idx 1)
         * Security conflict: Security OPEN (idx 2) AND Security CLOSE (idx 3)
         * ------------------------------------------------------------------ */
        if (ucHeld[0] && ucHeld[1])
        {
            /* Driver OPEN + CLOSE simultaneously */
            xEvent = CMD_CONFLICT_STOP;
            xQueueSend(xButtonQueue, &xEvent, 0U);
        }

        if (ucHeld[2] && ucHeld[3])
        {
            /* Security OPEN + CLOSE simultaneously */
            xEvent = CMD_CONFLICT_STOP;
            xQueueSend(xButtonQueue, &xEvent, 0U);
        }
    }
}
