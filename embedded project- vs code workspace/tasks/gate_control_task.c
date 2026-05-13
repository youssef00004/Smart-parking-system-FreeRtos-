/*
 * tasks/gate_control_task.c
 * Purpose: Medium-priority task (priority 2) that implements the 6-state
 *          gate FSM.  It blocks on xButtonQueue (with a short timeout) and
 *          also checks the three binary semaphores each iteration so it can
 *          respond to obstacle and limit-switch events raised by safety_task.
 *
 *          Security Priority Rule:
 *            Security commands override driver commands when they conflict.
 *            Within the same panel, OPEN + CLOSE simultaneously → safe stop.
 *
 *          State machine transitions are documented inline (→ state).
 *
 */

#include "../gate_system.h"

/* =========================================================================
 * Private helper: update gateState under mutex and push LED command.
 * ========================================================================= */
static void prvSetState(GateState_t eNew)
{
    xSemaphoreTake(xGateStateMutex, portMAX_DELAY);
    gateState = eNew;
    xSemaphoreGive(xGateStateMutex);

    xQueueSend(xLEDQueue, &eNew, 0U);         /* non-blocking – LED task drains fast */
}

/* =========================================================================
 * Private helper: read gateState under mutex.
 * ========================================================================= */
static GateState_t prvGetState(void)
{
    GateState_t eState;
    xSemaphoreTake(xGateStateMutex, portMAX_DELAY);
    eState = gateState;
    xSemaphoreGive(xGateStateMutex);
    return eState;
}

/* =========================================================================
 * vGateControlTask
 * ========================================================================= */
void vGateControlTask(void *pvParameters)
{
    (void)pvParameters;

    ButtonEvent_t xEvent;
    GateState_t   eState;

    /* --- Active-command flags (TC-13 / TC-14 security priority rule) ------- */
    static bool securityOpenActive  = false;
    static bool securityCloseActive = false;
    static bool driverOpenActive    = false;
    static bool driverCloseActive   = false;

    static bool       bReversingActive = false;
    static TickType_t xReverseEndTick  = 0U;

    for (;;)
    {
        /* ==================================================================
         * 0. Non-blocking REVERSING timer expiry check.
         *    Must be the very first thing checked each iteration so that the
         *    500 ms deadline is honoured even when the queue is busy.
         * ================================================================== */
        if (bReversingActive &&
            (xTaskGetTickCount() >= xReverseEndTick))
        {
            bReversingActive    = false;

            /* Clear all direction flags before transitioning so that any
             * stale PRESS events still in the queue cannot immediately
             * re-command the gate into CLOSING after the reversal ends. */
            driverOpenActive    = false;
            driverCloseActive   = false;
            securityOpenActive  = false;
            securityCloseActive = false;

            prvSetState(GATE_STOPPED_MIDWAY);

            /* Flush every event that accumulated in the queue while reversing
             * was active.  These are stale commands from before the obstacle
             * was handled; acting on them now would be unsafe. */
            while (xQueueReceive(xButtonQueue, &xEvent, 0) == pdTRUE)
            {
                /* discard – do not process */
            }
        }

        /* ==================================================================
         * 1. Check xObstacleSemaphore (non-blocking poll).
         *    TC-07 / TC-08: obstacle during CLOSING → start REVERSING timer.
         *    TC-09: obstacle during OPENING → semaphore consumed, no action.
         *    Obstacle during REVERSING: gate is already moving away; ignore.
         * ================================================================== */
        if (xSemaphoreTake(xObstacleSemaphore, 0) == pdTRUE)
        {
            eState = prvGetState();

            if (eState == GATE_CLOSING)
            {
                /* Clear all direction flags immediately.  This prevents any
                 * queued PRESS keep-alives from restarting CLOSING the moment
                 * REVERSING finishes.  Fresh commands require new button input
                 * after the gate has stopped. */
                driverOpenActive    = false;
                driverCloseActive   = false;
                securityOpenActive  = false;
                securityCloseActive = false;

                prvSetState(GATE_REVERSING);

                /* Start the non-blocking 500 ms timer instead of blocking. */
                bReversingActive = true;
                xReverseEndTick  = xTaskGetTickCount() +
                                   pdMS_TO_TICKS(REVERSING_DURATION_MS);
            }
            /* Gate already reversing → ignore (gate already moving to open) */
        }

        /* ==================================================================
         * 2. Check xOpenLimitSemaphore (non-blocking poll).
         * ================================================================== */
        if (xSemaphoreTake(xOpenLimitSemaphore, 0) == pdTRUE)
        {
            eState = prvGetState();

            if (eState == GATE_OPENING ||
                eState == GATE_REVERSING)
            {
                /* Gate reached the fully-open position */
                bReversingActive    = false;       /* cancel timer if running */
                driverOpenActive    = false;
                driverCloseActive   = false;
                securityOpenActive  = false;
                securityCloseActive = false;
                prvSetState(GATE_IDLE_OPEN);
            }
            /* TC-12: open limit in any other state → ignored              */
        }

        /* ==================================================================
         * 3. Check xClosedLimitSemaphore (non-blocking poll).
         *    TC-11 / TC-21: closed limit hit while CLOSING → IDLE_CLOSED.
         * ================================================================== */
        if (xSemaphoreTake(xClosedLimitSemaphore, 0) == pdTRUE)
        {
            eState = prvGetState();

            if (eState == GATE_CLOSING)
            {
                /* Gate reached the fully-closed position */
                driverCloseActive   = false;
                securityCloseActive = false;
                prvSetState(GATE_IDLE_CLOSED);
            }
            /* TC-12: closed limit in wrong state → ignored                */
        }

        /* ==================================================================
         * 4. Wait for the next button event (50 ms timeout so semaphores
         *    above are checked at least every 50 ms even with no button
         *    activity – keeps obstacle/limit response time bounded).
         * ================================================================== */
        if (xQueueReceive(xButtonQueue, &xEvent, pdMS_TO_TICKS(50U)) != pdTRUE)
        {
            /* No event this cycle; loop back to check semaphores again */
            continue;
        }

        /* While the obstacle reversal is still running, discard every button
         * event that arrives.  The queue flush in step 0 handles any that
         * accumulated before the timer expired; this catches events that
         * arrive in the window between timer expiry and the next iteration. */
        if (bReversingActive)
        {
            continue;
        }

        /* ==================================================================
         * 5. Update active-command flags from event.
         * ================================================================== */
        switch (xEvent)
        {
            /* --- Driver OPEN -------------------------------------------- */
            case BTN_DRIVER_OPEN_PRESS:
                driverOpenActive = true;
                break;
            case BTN_DRIVER_OPEN_RELEASE:
                driverOpenActive = false;
                break;

            /* --- Driver CLOSE ------------------------------------------- */
            case BTN_DRIVER_CLOSE_PRESS:
                driverCloseActive = true;
                break;
            case BTN_DRIVER_CLOSE_RELEASE:
                driverCloseActive = false;
                break;

            /* --- Security OPEN ------------------------------------------ */
            case BTN_SECURITY_OPEN_PRESS:
                securityOpenActive = true;
                break;
            case BTN_SECURITY_OPEN_RELEASE:
                securityOpenActive = false;
                break;

            /* --- Security CLOSE ----------------------------------------- */
            case BTN_SECURITY_CLOSE_PRESS:
                securityCloseActive = true;
                break;
            case BTN_SECURITY_CLOSE_RELEASE:
                securityCloseActive = false;
                break;

            /* --- Auto commands (one-touch tap) -------------------------- */
            case BTN_AUTO_OPEN:
                /* Treat as a momentary "open" with no ongoing hold flag.
                 * The gate will run autonomously until a limit semaphore fires
                 * or an explicit stop command arrives.                        */
                driverOpenActive  = false;   /* not a held button            */
                break;
            case BTN_AUTO_CLOSE:
                driverCloseActive = false;
                break;

            /* --- Conflict stop ------------------------------------------ */
            case CMD_CONFLICT_STOP:
                driverOpenActive    = false;
                driverCloseActive   = false;
                securityOpenActive  = false;
                securityCloseActive = false;
                break;

            default:
                break;
        }

        /* ==================================================================
         * 6. Resolve effective command using Security Priority Rule.
         *    TC-13: Driver CLOSE + Security OPEN  → security wins → OPEN
         *    TC-14: Driver OPEN  + Security CLOSE → security wins → CLOSE
         *    TC-15/16: OPEN+CLOSE same panel → CMD_CONFLICT_STOP → stop
         * ================================================================== */

        /* Define effective direction from flags */
        typedef enum { EFF_NONE, EFF_OPEN, EFF_CLOSE, EFF_STOP } EffCmd_t;
        EffCmd_t eEff;

        if (xEvent == CMD_CONFLICT_STOP)
        {
            eEff = EFF_STOP;    /* TC-15 / TC-16: same-panel conflict */
        }
        else if (securityOpenActive && securityCloseActive)
        {
            eEff = EFF_STOP;    /* security panel conflict             */
        }
        else if (securityOpenActive)
        {
            eEff = EFF_OPEN;    /* TC-13: security OPEN wins          */
        }
        else if (securityCloseActive)
        {
            eEff = EFF_CLOSE;   /* TC-14: security CLOSE wins         */
        }
        else if (driverOpenActive && driverCloseActive)
        {
            eEff = EFF_STOP;    /* driver panel conflict               */
        }
        else if (driverOpenActive)
        {
            eEff = EFF_OPEN;
        }
        else if (driverCloseActive)
        {
            eEff = EFF_CLOSE;
        }
        else if (xEvent == BTN_AUTO_OPEN)
        {
            eEff = EFF_OPEN;    /* TC-04 / TC-06: auto-open tap       */
        }
        else if (xEvent == BTN_AUTO_CLOSE)
        {
            eEff = EFF_CLOSE;   /* TC-05 / TC-06: auto-close tap      */
        }
        else
        {
            /* All flags released (or irrelevant event) */
            eEff = EFF_NONE;
        }

        /* ==================================================================
         * 7. Apply effective command to the state machine.
         * ================================================================== */
        eState = prvGetState();

        switch (eEff)
        {
            /* ----------------------------------------------------------
             * Effective: OPEN
             * ---------------------------------------------------------- */
            case EFF_OPEN:
                switch (eState)
                {
                    case GATE_IDLE_CLOSED:
                        /* TC-04: from fully closed → start opening */
                        prvSetState(GATE_OPENING);
                        break;

                    case GATE_STOPPED_MIDWAY:
                        /* TC-03 / TC-06: resume opening from midway */
                        prvSetState(GATE_OPENING);
                        break;

                    case GATE_CLOSING:
                        /* OPEN pressed while closing → reverse direction */
                        prvSetState(GATE_OPENING);
                        break;

                    case GATE_OPENING:
                    case GATE_IDLE_OPEN:
                    case GATE_REVERSING:
                        /* Already opening / open / reversing → no change */
                        break;
                }
                break;

            /* ----------------------------------------------------------
             * Effective: CLOSE
             * ---------------------------------------------------------- */
            case EFF_CLOSE:
                switch (eState)
                {
                    case GATE_IDLE_OPEN:
                        /* TC-05: from fully open → start closing */
                        prvSetState(GATE_CLOSING);
                        break;

                    case GATE_STOPPED_MIDWAY:
                        /* TC-03 / TC-06: resume closing from midway */
                        prvSetState(GATE_CLOSING);
                        break;

                    case GATE_OPENING:
                        /* CLOSE pressed while opening → reverse direction */
                        prvSetState(GATE_CLOSING);
                        break;

                    case GATE_CLOSING:
                    case GATE_IDLE_CLOSED:
                    case GATE_REVERSING:
                        /* Already closing / closed / reversing → no change */
                        break;
                }
                break;

            /* ----------------------------------------------------------
             * Effective: STOP (conflict or release in manual mode)
             * ---------------------------------------------------------- */
            case EFF_STOP:
                /* TC-01: held OPEN released → STOPPED_MIDWAY
                 * TC-02: held CLOSE released → STOPPED_MIDWAY
                 * TC-15: OPEN+CLOSE same panel (stopped) → stays stopped
                 * TC-16: OPEN+CLOSE same panel (moving) → STOPPED_MIDWAY */
                if (eState == GATE_OPENING  ||
                    eState == GATE_CLOSING  ||
                    eState == GATE_REVERSING)
                {
                    prvSetState(GATE_STOPPED_MIDWAY);
                }
                /* If already stopped or idle, nothing changes */
                break;

            /* ----------------------------------------------------------
             * Effective: NONE – all buttons released; stop manual motion.
             * Manual mode: both release events set flags to false, causing
             * EFF_NONE when no other button is held.
             * ---------------------------------------------------------- */
            case EFF_NONE:
                /* For MANUAL RELEASES (BTN_*_RELEASE events):
                 * If the gate was moving and this was the controlling button,
                 * transition to STOPPED_MIDWAY (TC-01, TC-02).             */
                if (xEvent == BTN_DRIVER_OPEN_RELEASE   ||
                    xEvent == BTN_DRIVER_CLOSE_RELEASE  ||
                    xEvent == BTN_SECURITY_OPEN_RELEASE ||
                    xEvent == BTN_SECURITY_CLOSE_RELEASE)
                {
                    if (eState == GATE_OPENING || eState == GATE_CLOSING)
                    {
                        prvSetState(GATE_STOPPED_MIDWAY);
                    }
                }
                break;
        }
    }
}
