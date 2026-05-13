# Smart Parking Garage Gate – Test Guide
## Test Cases TC-01 through TC-21

---

### TC-01 · Power-On Default State
**Stimulus:** MCU reset / power-on.  
**Expected:** `g_GateFSM.state == GATE_IDLE_CLOSED`, both LEDs off.  
**Code path:** `FSM_Init()` in `gate_fsm.c` explicitly sets `state = GATE_IDLE_CLOSED`.

---

### TC-02 · Driver Manual Open – Gate Starts Moving
**Stimulus:** Press and **hold** `BTN_DRIVER_OPEN` (PF4 / SW1) continuously.  
**Expected:** `Input_Task` enqueues `BTN_EVT_PRESS`; `Control_Task` calls `FSM_ProcessButtonEvent()`; state → `GATE_OPENING`, `moveMode = MOVE_MANUAL`; Green LED ON.  
**Code path:** `gate_fsm.c` → `FSM_ProcessButtonEvent()` – PRESS branch, `prvIsOpenCommand()` from `GATE_IDLE_CLOSED`.

---

### TC-03 · Driver Manual Open Release – Gate Stops Midway
**Stimulus:** Release `BTN_DRIVER_OPEN` after holding **≥ 500 ms** (long hold).  
**Expected:** `Input_Task` sends `BTN_EVT_RELEASE` with `duration_ticks ≥ TICKS_ONE_TOUCH_LIMIT`; FSM → `GATE_STOPPED_MIDWAY`; LEDs blink.  
**Code path:** `gate_fsm.c` → RELEASE branch, `duration >= TICKS_ONE_TOUCH_LIMIT` → stop.

---

### TC-04 · Driver One-Touch Open – Brief Tap
**Stimulus:** Tap `BTN_DRIVER_OPEN` for **< 500 ms**, then release.  
**Expected:** On PRESS: `GATE_OPENING`, `MOVE_MANUAL`. On RELEASE: `duration < TICKS_ONE_TOUCH_LIMIT` → `moveMode = MOVE_AUTO`. Gate continues to open limit unattended.  
**Code path:** `gate_fsm.c` → RELEASE branch, `duration < TICKS_ONE_TOUCH_LIMIT` → `MOVE_AUTO`.

---

### TC-05 · Open Limit Switch Reached
**Stimulus:** `LIMIT_OPEN_PIN` (PB0) goes LOW while `GATE_OPENING`.  
**Expected:** `GPIOPortB_ISRHandler()` fires, gives `xLimitSwitchSem` with `g_ucLimitID = LIMIT_ID_OPEN`; `vControlTask` calls `FSM_ProcessLimitSwitch(LIMIT_ID_OPEN)`; state → `GATE_IDLE_OPEN`; LEDs off.  
**Code path:** `io_handler.c` ISR → `gate_fsm.c` `FSM_ProcessLimitSwitch()` OPEN branch.

---

### TC-06 · Driver Manual Close – Gate Starts Closing
**Stimulus:** Press and **hold** `BTN_DRIVER_CLOSE` (PF0 / SW2) from `GATE_IDLE_OPEN`.  
**Expected:** `GATE_CLOSING`, `MOVE_MANUAL`; Red LED ON.  
**Code path:** `gate_fsm.c` → PRESS, `prvIsCloseCommand()` from `GATE_IDLE_OPEN`.

---

### TC-07 · Driver Manual Close Release – Gate Stops Midway
**Stimulus:** Release `BTN_DRIVER_CLOSE` after **≥ 500 ms** hold.  
**Expected:** `GATE_STOPPED_MIDWAY`; LEDs blink.  
**Code path:** RELEASE branch, `duration >= TICKS_ONE_TOUCH_LIMIT`.

---

### TC-08 · Driver One-Touch Close – Brief Tap
**Stimulus:** Tap `BTN_DRIVER_CLOSE` for **< 500 ms**, then release.  
**Expected:** `MOVE_AUTO`; gate travels autonomously to close limit.  
**Code path:** RELEASE branch, `duration < TICKS_ONE_TOUCH_LIMIT` → `MOVE_AUTO`.

---

### TC-09 · Close Limit Switch Reached
**Stimulus:** `LIMIT_CLOSE_PIN` (PB1) goes LOW while `GATE_CLOSING`.  
**Expected:** ISR gives `xLimitSwitchSem` with `g_ucLimitID = LIMIT_ID_CLOSE`; state → `GATE_IDLE_CLOSED`; LEDs off.  
**Code path:** `io_handler.c` ISR → `FSM_ProcessLimitSwitch(LIMIT_ID_CLOSE)`.

---

### TC-10 · Obstacle Detected While Closing
**Stimulus:** `OBSTACLE_PIN` (PB2) falls LOW while gate is in `GATE_CLOSING`.  
**Expected:**  
  1. ISR gives `xObstacleSem`.  
  2. `vSafetyTask` (highest priority) unblocks and calls `FSM_ProcessObstacle()`.  
  3. State → `GATE_REVERSING`; `reverseStartTick` stamped; Green LED ON.  
**Code path:** `io_handler.c` ISR → `vSafetyTask` → `gate_fsm.c` `FSM_ProcessObstacle()`.

---

### TC-11 · Reversal Timer Expires → STOPPED_MIDWAY
**Stimulus:** `TICKS_REVERSE_ACTION` (500 ms) elapse after TC-10.  
**Expected:** `vControlTask` detects `(now – reverseStartTick) >= TICKS_REVERSE_ACTION`; state → `GATE_STOPPED_MIDWAY`; LEDs blink.  
**Code path:** `gate_fsm.c` `vControlTask()` – reversal timeout block.

---

### TC-12 · Security OPEN Overrides Active Closing
**Stimulus:** Gate is in `GATE_CLOSING`; press `BTN_SECURITY_OPEN` (PE1).  
**Expected:** `prvIsSecuritySource()` returns true; state → `GATE_OPENING`; Green LED ON.  
**Code path:** `gate_fsm.c` PRESS, `prvIsOpenCommand()` from `GATE_CLOSING`, security branch.

---

### TC-13 · Security CLOSE Overrides Active Opening
**Stimulus:** Gate is in `GATE_OPENING`; press `BTN_SECURITY_CLOSE` (PE2).  
**Expected:** `prvIsSecuritySource()` returns true; state → `GATE_CLOSING`; Red LED ON.  
**Code path:** `gate_fsm.c` PRESS, `prvIsCloseCommand()` from `GATE_OPENING`, security branch.

---

### TC-14 · Security STOP Force-Stops Gate
**Stimulus:** Press `BTN_SECURITY_STOP` (PE3) in any moving state.  
**Expected:** Rule 2 fires unconditionally; state → `GATE_STOPPED_MIDWAY`; LEDs blink.  
**Code path:** `gate_fsm.c` `FSM_ProcessButtonEvent()` – Rule 2 block (before open/close logic).

---

### TC-15 · Simultaneous OPEN + CLOSE → Emergency Stop
**Stimulus:** Both an OPEN button (e.g. PF4) and a CLOSE button (e.g. PF0) held at the same time.  
**Expected:** `vInputTask` detects `ulActiveMask & ulOpenMask` AND `ulActiveMask & ulCloseMask`; enqueues `BTN_EVT_EMERGENCY_STOP`; FSM → `GATE_STOPPED_MIDWAY`.  
**Code path:** `io_handler.c` `vInputTask()` conflict check → `gate_fsm.c` Rule 1.

---

### TC-16 · Resume Opening from STOPPED_MIDWAY
**Stimulus:** Gate in `GATE_STOPPED_MIDWAY`; press any OPEN button.  
**Expected:** State → `GATE_OPENING`, `MOVE_MANUAL`; Green LED ON.  
**Code path:** `gate_fsm.c` PRESS, `prvIsOpenCommand()` from `GATE_STOPPED_MIDWAY`.

---

### TC-17 · Resume Closing from STOPPED_MIDWAY
**Stimulus:** Gate in `GATE_STOPPED_MIDWAY`; press any CLOSE button.  
**Expected:** State → `GATE_CLOSING`, `MOVE_MANUAL`; Red LED ON.  
**Code path:** `gate_fsm.c` PRESS, `prvIsCloseCommand()` from `GATE_STOPPED_MIDWAY`.

---

### TC-18 · Driver STOP While Opening
**Stimulus:** Gate in `GATE_OPENING`; press `BTN_DRIVER_STOP` (PE0).  
**Expected:** Rule 3 fires (`GATE_OPENING` is a moving state); state → `GATE_STOPPED_MIDWAY`.  
**Code path:** `gate_fsm.c` `FSM_ProcessButtonEvent()` – Rule 3 block.

---

### TC-19 · Pedestrian OPEN Button
**Stimulus:** Press `BTN_PEDESTRIAN_OPEN` (PE4) from `GATE_IDLE_CLOSED`.  
**Expected:** `prvIsOpenCommand(BTN_PEDESTRIAN_OPEN)` returns true; same PRESS → OPENING and RELEASE → one-touch/manual logic as the driver OPEN button.  
**Code path:** `gate_fsm.c` PRESS, `prvIsOpenCommand()` includes `BTN_PEDESTRIAN_OPEN`.

---

### TC-20 · Button Debounce – Glitch Shorter Than 30 ms Ignored
**Stimulus:** Mechanical bounce produces a LOW pulse of < 30 ms on a button pin.  
**Expected:** `vInputTask` samples every `TICKS_TO_DEBOUNCE` (30 ms). A sub-period glitch is not visible between samples and therefore never enqueues an event.  
**Code path:** `io_handler.c` `vInputTask()` – `vTaskDelay(TICKS_TO_DEBOUNCE)` sample interval.

---

### TC-21 · Reversal Reaches Open Limit Before Timer Expires
**Stimulus:** After TC-10 the gate is in `GATE_REVERSING`; `LIMIT_OPEN_PIN` fires before 500 ms elapses.  
**Expected:** ISR gives `xLimitSwitchSem`; `vControlTask` calls `FSM_ProcessLimitSwitch(LIMIT_ID_OPEN)`; `GATE_REVERSING` is handled in the OPEN-limit branch; state → `GATE_IDLE_OPEN`; LEDs off.  
**Code path:** `gate_fsm.c` `FSM_ProcessLimitSwitch()` – `GATE_REVERSING` listed alongside `GATE_OPENING` in the LIMIT_ID_OPEN branch.

---

## IPC Mapping Summary

| Mechanism | Object | Producer | Consumer | Purpose |
|---|---|---|---|---|
| Queue | `xButtonQueue` | `vInputTask` | `vControlTask` | Button events with ID + duration |
| Binary Semaphore | `xLimitSwitchSem` | ISR (`GPIOPortB_ISRHandler`) | `vControlTask` | Immediate limit-switch notification |
| Binary Semaphore | `xObstacleSem` | ISR (`GPIOPortB_ISRHandler`) | `vSafetyTask` | Immediate obstacle notification |
| Mutex | `xGateStateMutex` | Any task writing state | Any task reading state | Protects `g_GateFSM` from races |
