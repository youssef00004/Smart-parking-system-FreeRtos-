# Smart Parking Garage Gate System — Test Case Mapping

**Target**: Tiva-C TM4C123GH6PM, 80 MHz  
**RTOS**: FreeRTOS (preemptive, 1 kHz tick)  
**Build**: TivaWare driverlib + FreeRTOS Cortex-M4F port

---

## Project File Structure

```
embedded project/
├── main.c                       Entry point; hardware init, IPC creation, task creation
├── gate_system.h                Shared types, pin macros, RTOS handle externs
├── gate_system.c                vGPIOInit() – GPIO + UART peripheral setup
├── FreeRTOSConfig.h             Kernel configuration (80 MHz, 1 kHz tick, heap 16 kB)
├── tasks/
│   ├── input_task.c             Debounce, mode detection, button event queuing
│   ├── gate_control_task.c      FSM dispatcher, security priority, conflict resolution
│   ├── led_control_task.c       PF3/PF1 LED output driven by state commands
│   ├── safety_task.c            Obstacle + limit switch polling (10 ms)
│   └── status_task.c            UART0 state printer (500 ms)
└── README.md                    This file
```

---

## Task Priority Table

| Task              | Priority | Stack (words) | Period    |
|-------------------|----------|---------------|-----------|
| vSafetyTask       | 4        | 256           | 10 ms     |
| vInputTask        | 3        | 256           | 20 ms     |
| vGateControlTask  | 2        | 512           | event-driven (10 ms timeout) |
| vLEDControlTask   | 2        | 128           | event-driven (portMAX_DELAY) |
| vStatusTask       | 1        | 128           | 500 ms    |

---

## IPC Object Summary

| Handle                 | Type           | Producer          | Consumer           |
|------------------------|----------------|-------------------|--------------------|
| xButtonQueue (depth 10)| Queue          | input_task        | gate_control_task  |
| xLEDQueue    (depth 5) | Queue          | gate_control_task | led_control_task   |
| xObstacleSemaphore     | Binary sema.   | safety_task       | gate_control_task  |
| xOpenLimitSemaphore    | Binary sema.   | safety_task       | gate_control_task  |
| xClosedLimitSemaphore  | Binary sema.   | safety_task       | gate_control_task  |
| xGateStateMutex        | Mutex          | gate_control_task | all readers        |

---

## Test Case → Code Mapping

### TC-01 — Manual hold OPEN → Green LED ON → release → STOPPED_MIDWAY

**Scenario**: Hold Driver OPEN (PE0) for ≥ 300 ms, then release.

**Code path**:
1. `input_task.c` – `BTN_DRIVER_OPEN_PRESS` enqueued on press; repeated every 50 ms while held; on release with `xHeldFor ≥ 300 ms` → `BTN_DRIVER_OPEN_RELEASE` enqueued.
2. `gate_control_task.c` – `BTN_DRIVER_OPEN_PRESS` → `driverOpenActive = true` → `EFF_OPEN` → from `GATE_IDLE_CLOSED`: `prvSetState(GATE_OPENING)`.
3. `led_control_task.c` – receives `GATE_OPENING` → `PIN_GREEN_LED` ON.
4. `gate_control_task.c` – `BTN_DRIVER_OPEN_RELEASE` → `driverOpenActive = false` → `EFF_NONE` → release event in `GATE_OPENING` → `prvSetState(GATE_STOPPED_MIDWAY)`.
5. `led_control_task.c` – receives `GATE_STOPPED_MIDWAY` → both LEDs OFF.

---

### TC-02 — Manual hold CLOSE → Red LED ON → release → STOPPED_MIDWAY

**Scenario**: From `GATE_IDLE_OPEN`, hold Driver CLOSE (PE1) ≥ 300 ms, then release.

**Code path**: Mirror of TC-01 using `BTN_DRIVER_CLOSE_PRESS/RELEASE` → `GATE_CLOSING` → Red LED ON → `GATE_STOPPED_MIDWAY` on release.

---

### TC-03 — Manual from STOPPED_MIDWAY in both directions

**Scenario**: From `GATE_STOPPED_MIDWAY`, hold OPEN → moves; release → stops again. Then hold CLOSE → moves; release → stops.

**Code path**:
- `gate_control_task.c` – `EFF_OPEN` in `GATE_STOPPED_MIDWAY` → `prvSetState(GATE_OPENING)`.
- Release → `EFF_NONE` + release event → `prvSetState(GATE_STOPPED_MIDWAY)`.
- `EFF_CLOSE` in `GATE_STOPPED_MIDWAY` → `prvSetState(GATE_CLOSING)` → same pattern.

---

### TC-04 — Auto tap OPEN from IDLE_CLOSED → OPENING until Open Limit → IDLE_OPEN

**Scenario**: Brief tap (< 300 ms) on Driver OPEN from `GATE_IDLE_CLOSED`.

**Code path**:
1. `input_task.c` – press + release with `xHeldFor < 300 ms` → enqueues `BTN_AUTO_OPEN`.
2. `gate_control_task.c` – `BTN_AUTO_OPEN` → `eEff = EFF_OPEN` → `prvSetState(GATE_OPENING)`. `driverOpenActive` stays `false` (auto mode, no held flag).
3. Gate runs. `safety_task.c` detects Open Limit (PE4) falling edge → `xSemaphoreGive(xOpenLimitSemaphore)`.
4. `gate_control_task.c` – `xSemaphoreTake(xOpenLimitSemaphore, 0) == pdTRUE` while in `GATE_OPENING` → `prvSetState(GATE_IDLE_OPEN)`.

---

### TC-05 — Auto tap CLOSE from IDLE_OPEN → CLOSING until Closed Limit → IDLE_CLOSED

**Scenario**: Brief tap on Driver CLOSE from `GATE_IDLE_OPEN`.

**Code path**: Mirror of TC-04 using `BTN_AUTO_CLOSE` → `GATE_CLOSING` → `xClosedLimitSemaphore` → `GATE_IDLE_CLOSED`.

---

### TC-06 — Auto from STOPPED_MIDWAY

**Scenario**: Brief tap OPEN or CLOSE from `GATE_STOPPED_MIDWAY`.

**Code path**:
- `BTN_AUTO_OPEN` → `EFF_OPEN` in `GATE_STOPPED_MIDWAY` → `prvSetState(GATE_OPENING)`.
- `BTN_AUTO_CLOSE` → `EFF_CLOSE` in `GATE_STOPPED_MIDWAY` → `prvSetState(GATE_CLOSING)`.
- Autonomous run to limit same as TC-04/TC-05.

---

### TC-07 — Auto-close obstacle → REVERSING 500 ms → STOPPED_MIDWAY

**Scenario**: Gate in `GATE_CLOSING` (auto mode). Obstacle button (PF4) pressed.

**Code path**:
1. `safety_task.c` – detects PF4 falling edge; reads `gateState == GATE_CLOSING` under mutex → `xSemaphoreGive(xObstacleSemaphore)`.
2. `gate_control_task.c` – `xSemaphoreTake(xObstacleSemaphore, 0) == pdTRUE` in `GATE_CLOSING` → `prvSetState(GATE_REVERSING)` (Green LED ON) → `vTaskDelay(500 ms)` → `prvSetState(GATE_STOPPED_MIDWAY)` (both OFF).

---

### TC-08 — Manual-close (held) obstacle overrides → same REVERSING behaviour

**Scenario**: Gate in `GATE_CLOSING` (manual, button held). Obstacle detected.

**Code path**: Identical to TC-07 (obstacle semaphore path is independent of manual/auto mode flag). `safety_task` does not distinguish; `gate_control_task` acts on state alone.

---

### TC-09 — Obstacle during OPENING → ignored

**Scenario**: Gate in `GATE_OPENING`. Obstacle button pressed.

**Code path**:
- `safety_task.c` – reads `gateState == GATE_OPENING` → condition `eCurrentState == GATE_CLOSING || eCurrentState == GATE_REVERSING` is false → semaphore **not** given.
- Even if semaphore somehow reached `gate_control_task`, the guard `if (eState == GATE_CLOSING)` rejects it.

---

### TC-10 — Open Limit during OPENING → IDLE_OPEN

**Code path**: `safety_task.c` detects PE4 falling edge → `xSemaphoreGive(xOpenLimitSemaphore)`. `gate_control_task.c` polls semaphore → `eState == GATE_OPENING` → `prvSetState(GATE_IDLE_OPEN)`.

---

### TC-11 — Closed Limit during CLOSING → IDLE_CLOSED

**Code path**: Mirror of TC-10 using PE5 → `xClosedLimitSemaphore` → `GATE_IDLE_CLOSED`.

---

### TC-12 — Wrong limit button → no effect

**Scenario**: Open Limit pressed while gate is `GATE_CLOSING` (or vice versa).

**Code path**:
- `gate_control_task.c` – `xOpenLimitSemaphore` taken; guard `if (eState == GATE_OPENING)` fails → no state change.
- Similarly for closed limit in wrong state.

---

### TC-13 — Driver CLOSE + Security OPEN simultaneously → gate OPENS

**Scenario**: Driver CLOSE held, Security OPEN pressed.

**Code path**:
1. `BTN_DRIVER_CLOSE_PRESS` → `driverCloseActive = true`.
2. `BTN_SECURITY_OPEN_PRESS` → `securityOpenActive = true`.
3. Resolution: `securityOpenActive && !securityCloseActive` → `eEff = EFF_OPEN`.
4. Security priority overrides driver close command → `prvSetState(GATE_OPENING)`.

---

### TC-14 — Driver OPEN + Security CLOSE simultaneously → gate CLOSES

**Code path**: Mirror of TC-13: `securityCloseActive = true` → `eEff = EFF_CLOSE` → `prvSetState(GATE_CLOSING)`.

---

### TC-15 — OPEN + CLOSE same panel (stopped) → stays stopped

**Scenario**: Gate at rest. Driver OPEN + Driver CLOSE pressed together.

**Code path**:
1. `input_task.c` – both `ucHeld[0]` and `ucHeld[1]` true → `CMD_CONFLICT_STOP` enqueued.
2. `gate_control_task.c` – `CMD_CONFLICT_STOP` → `eEff = EFF_STOP` → guard `if (eState == GATE_OPENING || CLOSING || REVERSING)` fails for idle/stopped states → no change.

---

### TC-16 — OPEN + CLOSE same panel (moving) → STOPPED_MIDWAY

**Scenario**: Gate in `GATE_OPENING` or `GATE_CLOSING`. Driver OPEN + CLOSE both held.

**Code path**:
1. `input_task.c` → `CMD_CONFLICT_STOP` enqueued.
2. `gate_control_task.c` – `EFF_STOP` in `GATE_OPENING` or `GATE_CLOSING` → `prvSetState(GATE_STOPPED_MIDWAY)`.

---

### TC-19 — Rapid button presses → queue never loses events

**Design**: `xButtonQueue` created with depth 10 (`xQueueCreate(10, sizeof(ButtonEvent_t))`). `input_task` polls every 20 ms generating at most one event per button per cycle (4 buttons = max 4 events + 2 conflict checks = 6 events per 20 ms). Queue depth 10 easily absorbs bursts. All `xQueueSend()` calls in `input_task` are non-blocking (`timeout = 0`) so the task never stalls, and queue depth prevents loss under normal conditions.

---

### TC-20 — Mutex prevents race on gateState

**Design**: Every read and write of `gateState` goes through `prvGetState()` / `prvSetState()` (in `gate_control_task.c`) and `vStatusTask` both of which call `xSemaphoreTake(xGateStateMutex, portMAX_DELAY)` before accessing the variable. The `safety_task` also takes the mutex before reading `gateState` for obstacle validation. No task accesses `gateState` directly outside the mutex.

---

### TC-21 — Semaphore signals limit buttons for immediate response

**Design**: `safety_task` runs at the highest priority (4) and polls every 10 ms. Upon a falling edge on PE4 (open limit) or PE5 (closed limit) it immediately calls `xSemaphoreGive()`. `gate_control_task` checks both semaphores at the top of every loop iteration (non-blocking `xSemaphoreTake(..., 0)`) before waiting on the queue. Maximum latency = 10 ms poll period + one queue-receive timeout (10 ms) = 20 ms worst case, well within mechanical gate response time.

---

## GPIO Pin Quick Reference

| Signal            | Port/Pin | Direction | Active | Pull |
|-------------------|----------|-----------|--------|------|
| Driver OPEN btn   | PE0      | Input     | LOW    | WPU  |
| Driver CLOSE btn  | PE1      | Input     | LOW    | WPU  |
| Security OPEN btn | PE2      | Input     | LOW    | WPU  |
| Security CLOSE btn| PE3      | Input     | LOW    | WPU  |
| Open Limit sw     | PE4      | Input     | LOW    | WPU  |
| Closed Limit sw   | PE5      | Input     | LOW    | WPU  |
| Obstacle (SW1)    | PF4      | Input     | LOW    | WPU  |
| Green LED         | PF3      | Output    | HIGH   | —    |
| Red LED           | PF1      | Output    | HIGH   | —    |

WPU = Weak Pull-Up enabled (2 mA)
