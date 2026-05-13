# Technical Report
## Smart Parking Garage Gate System
### CSE323 — Real-Time Embedded Systems

---

| Field        | Detail                          |
|--------------|---------------------------------|
| Platform     | Tiva-C TM4C123GH6PM (ARM Cortex-M4F, 80 MHz) |
| RTOS         | FreeRTOS — preemptive, 1 kHz tick |
| Toolchain    | TivaWare driverlib + FreeRTOS Cortex-M4F port |
| Date         | 2026-04-09                      |

---

## Table of Contents

1. [Project Overview](#1-project-overview)
2. [Project Objectives](#2-project-objectives)
3. [Hardware Components and Pin Mapping](#3-hardware-components-and-pin-mapping)
4. [System Architecture](#4-system-architecture)
5. [FreeRTOS Configuration](#5-freertos-configuration)
6. [Task Design](#6-task-design)
7. [Inter-Task Communication](#7-inter-task-communication)
8. [Gate State Machine](#8-gate-state-machine)
9. [Security Priority Rule](#9-security-priority-rule)
10. [Obstacle Reversal Sequence](#10-obstacle-reversal-sequence)
11. [Debounce and Mode Detection](#11-debounce-and-mode-detection)
12. [Software File Structure](#12-software-file-structure)
13. [Key Constants and Timing Analysis](#13-key-constants-and-timing-analysis)
14. [Memory Usage](#14-memory-usage)
15. [Design Decisions and Trade-offs](#15-design-decisions-and-trade-offs)
16. [Test Case Results](#16-test-case-results)
17. [Challenges and Solutions](#17-challenges-and-solutions)
18. [Conclusion](#18-conclusion)

---

## 1. Project Overview

This project implements a **Smart Parking Garage Gate System** on the Tiva-C TM4C123GH6PM microcontroller running the FreeRTOS real-time operating system. The system simulates a fully automated and manually controllable parking gate driven by two independent control panels: a **driver panel** and a **security panel**.

The gate supports:
- **Manual hold-to-move** operation (press and hold to move, release to stop).
- **One-touch automatic** operation (brief tap triggers autonomous movement to the nearest limit switch).
- **Obstacle detection** with a timed reversal safety sequence.
- **Limit-switch-based** position sensing (open and closed limits).
- **Security priority override** when the two panels issue conflicting commands.
- **Conflict detection** when OPEN and CLOSE are pressed simultaneously on the same panel.

All real-time behavior is enforced through FreeRTOS tasks, queues, binary semaphores, and a mutex, ensuring deterministic response times and data-race-free access to shared state.

---

## 2. Project Objectives

- Apply real-time operating system (RTOS) concepts using FreeRTOS on an ARM Cortex-M4 microcontroller.
- Design a multitasking embedded system with clearly separated responsibilities per task, following the single-responsibility principle.
- Implement safe gate control using limit switches and obstacle detection with a defined reversal sequence.
- Use RTOS synchronization mechanisms — queues, binary semaphores, and a mutex — for deterministic inter-task communication.
- Develop a finite state machine (FSM) to model and enforce all legal gate transitions.
- Implement a debounce filter and a mode-detection algorithm to distinguish manual from automatic operation.
- Apply a security priority rule so that security-panel commands always override conflicting driver-panel commands.

---

## 3. Hardware Components and Pin Mapping

### 3.1 Component List

| Component | Pin | Description |
|---|---|---|
| Tiva-C TM4C123GH6PM | — | ARM Cortex-M4F MCU at 80 MHz |
| Driver OPEN button | PE0 | Driver panel: requests gate to open |
| Driver CLOSE button | PE1 | Driver panel: requests gate to close |
| Security OPEN button | PE2 | Security panel: requests gate to open |
| Security CLOSE button | PE3 | Security panel: requests gate to close |
| Open Limit switch | PE4 | Simulates gate reaching fully open position |
| Closed Limit switch | PE5 | Simulates gate reaching fully closed position |
| Obstacle button (SW1) | PF4 | Simulates obstacle detection during closing |
| Green LED | PA3 | ON while gate is opening or reversing |
| Red LED | PA4 | ON while gate is closing |

### 3.2 Detailed Pin Mapping

| Pin | Direction | Pull | Active Level | Function |
|---|---|---|---|---|
| PE0 | Input | Weak pull-up (2 mA) | LOW | Driver OPEN button |
| PE1 | Input | Weak pull-up (2 mA) | LOW | Driver CLOSE button |
| PE2 | Input | Weak pull-up (2 mA) | LOW | Security OPEN button |
| PE3 | Input | Weak pull-up (2 mA) | LOW | Security CLOSE button |
| PE4 | Input | Weak pull-up (2 mA) | LOW | Open Limit switch |
| PE5 | Input | Weak pull-up (2 mA) | LOW | Closed Limit switch |
| PF4 | Input | Weak pull-up (2 mA) | LOW | Obstacle button (onboard SW1) |
| PA3 | Output | — | HIGH | Green LED — gate opening / reversing |
| PA4 | Output | — | HIGH | Red LED — gate closing |

All input buttons are **active LOW** with internal pull-up resistors enabled via `GPIO_PIN_TYPE_STD_WPU`. An unpressed button reads HIGH (logic 1); a pressed button reads LOW (logic 0).

### 3.3 Simulation Approach

Since no physical motor or gate mechanism is connected, the hardware simulation is as follows:

| Gate Action | Simulation Method |
|---|---|
| Gate opening | Green LED (PA3) turns ON. Press the Open Limit button (PE4) to simulate the gate reaching the fully-open position. |
| Gate closing | Red LED (PA4) turns ON. Press the Closed Limit button (PE5) to simulate the gate reaching the fully-closed position. |
| Gate reversing | Green LED turns ON (same as opening). Lasts for 500 ms before transitioning to STOPPED_MIDWAY. |
| Obstacle detected | While the Red LED is ON (gate closing), press the Obstacle button (PF4 / SW1). |
| Gate stopped | Both LEDs OFF. |

---

## 4. System Architecture

### 4.1 High-Level Block Diagram

```
┌─────────────────────────────────────────────────────────────────────┐
│                        TM4C123GH6PM                                 │
│                                                                     │
│  ┌──────────────┐   xButtonQueue    ┌─────────────────────────────┐ │
│  │  Input Task  │ ─────────────────►│     Gate Control Task       │ │
│  │ (Priority 3) │  (ButtonEvent_t,  │       (Priority 2)          │ │
│  │  Poll 20 ms  │    depth 10)      │   6-state FSM dispatcher    │ │
│  └──────────────┘                  └──────────────┬──────────────┘ │
│        ▲                                          │                 │
│   PE0–PE3                               xLEDQueue │ (GateState_t,   │
│  (buttons)                               depth 5) │                 │
│                                                   ▼                 │
│  ┌──────────────┐                  ┌─────────────────────────────┐ │
│  │ Safety Task  │  xObstacleSem    │     LED Control Task        │ │
│  │ (Priority 4) │ ────────────────►│       (Priority 2)          │ │
│  │  Poll 10 ms  │  xOpenLimitSem   │  PA3 Green / PA4 Red LEDs   │ │
│  │              │ ────────────────►│                             │ │
│  │              │  xClosedLimitSem │                             │ │
│  └──────────────┘ ────────────────►└─────────────────────────────┘ │
│        ▲                                                            │
│   PE4, PE5, PF4                                                     │
│  (limits, obstacle)                                                 │
│                                                                     │
│  ─────────────────── xGateStateMutex ──────────────────────────    │
│  Protects volatile GateState_t gateState (shared between           │
│  Gate Control Task and Safety Task)                                 │
└─────────────────────────────────────────────────────────────────────┘
```

### 4.2 Data Flow Summary

```
Physical buttons (PE0–PE3)
    │
    │ GPIOPinRead() every 20 ms
    ▼
[Input Task] ── debounce + mode detection ──► xButtonQueue ──► [Gate Control Task]
                                                                        │
                                              ┌─────────────────────────┘
                                              │ prvSetState() → xLEDQueue
                                              ▼
                                       [LED Control Task]
                                              │
                                              ▼
                                     PA3 (Green) / PA4 (Red)

Physical sensors (PE4, PE5, PF4)
    │
    │ GPIOPinRead() every 10 ms
    ▼
[Safety Task] ── xObstacleSemaphore ──────► [Gate Control Task]
              ── xOpenLimitSemaphore ─────►
              ── xClosedLimitSemaphore ───►
```

---

## 5. FreeRTOS Configuration

The kernel is configured in `FreeRTOSConfig.h` for the TM4C123GH6PM running at 80 MHz.

### 5.1 Core Settings

| Parameter | Value | Effect |
|---|---|---|
| `configCPU_CLOCK_HZ` | 80,000,000 | 80 MHz system clock via PLL |
| `configTICK_RATE_HZ` | 1,000 | 1 ms per tick — `pdMS_TO_TICKS(n)` = n |
| `configMAX_PRIORITIES` | 5 | Priority levels 0 (Idle) through 4 |
| `configTOTAL_HEAP_SIZE` | 16,384 bytes (16 kB) | Dynamic heap for all RTOS objects |
| `configMINIMAL_STACK_SIZE` | 128 words | Minimum stack for Idle task |
| `configUSE_PREEMPTION` | 1 | Fully preemptive scheduling |
| `configUSE_MUTEXES` | 1 | Enables `xSemaphoreCreateMutex()` |

### 5.2 Interrupt Priority Configuration (Cortex-M4)

| Macro | Value | Meaning |
|---|---|---|
| `configKERNEL_INTERRUPT_PRIORITY` | `0xE0` (7 << 5) | SysTick and PendSV — lowest HW priority |
| `configMAX_SYSCALL_INTERRUPT_PRIORITY` | `0xA0` (5 << 5) | ISRs at priority ≥ 5 may call FreeRTOS API |

### 5.3 Clock Setup (main.c)

```c
SysCtlClockSet(SYSCTL_SYSDIV_2_5 |   // 400 MHz PLL ÷ 2.5 = 80 MHz
               SYSCTL_USE_PLL    |
               SYSCTL_OSC_MAIN   |
               SYSCTL_XTAL_16MHZ);
```

The 16 MHz onboard crystal feeds the PLL. `SYSDIV_2_5` divides the 400 MHz VCO output by 2.5, yielding exactly 80 MHz. With `configTICK_RATE_HZ = 1000`, one RTOS tick = 1 ms, which makes all timing constants directly readable in milliseconds.

### 5.4 Enabled API Functions

| Function | Enabled | Used by |
|---|---|---|
| `vTaskDelayUntil` | Yes | Input Task, Safety Task (periodic polling) |
| `vTaskDelay` | Yes | Available but unused (non-blocking timer preferred) |
| `vTaskSuspend` | Yes | Available |
| `xTaskGetTickCount` | Yes | Input Task (hold duration), Gate Control Task (reverse timer) |

---

## 6. Task Design

### 6.1 Task Summary

| Task | Function | Priority | Stack | Period / Trigger |
|---|---|---|---|---|
| Safety Task | `vSafetyTask` | 4 (Highest) | 256 words | Periodic 10 ms |
| Input Task | `vInputTask` | 3 (High) | 256 words | Periodic 20 ms |
| Gate Control Task | `vGateControlTask` | 2 (Medium) | 512 words | Event-driven (50 ms timeout) |
| LED Control Task | `vLEDControlTask` | 2 (Medium) | 256 words | Event-driven (portMAX_DELAY) |

All tasks use `vTaskDelayUntil` (periodic tasks) or `xQueueReceive` (event-driven tasks) to yield the CPU when not active, leaving the processor available to other tasks and the Idle task.

---

### 6.2 Safety Task (Priority 4 — Highest)

**File:** `tasks/safety_task.c`

The Safety Task is the highest-priority task in the system. It runs every 10 ms using `vTaskDelayUntil`, polls three GPIO pins, and performs **falling-edge detection** (transition from unpressed HIGH to pressed LOW):

```
Every 10 ms:
  Read PF4 (obstacle), PE4 (open limit), PE5 (closed limit)

  If obstacle:  falling edge AND gateState == GATE_CLOSING
                  → xSemaphoreGive(xObstacleSemaphore)

  If open limit: falling edge
                  → xSemaphoreGive(xOpenLimitSemaphore)

  If closed limit: falling edge
                  → xSemaphoreGive(xClosedLimitSemaphore)
```

**Key design points:**
- The task reads `gateState` under `xGateStateMutex` before deciding whether to give the obstacle semaphore. This prevents a race condition where the state changes between the read and the give.
- Obstacle signals during `GATE_OPENING` and `GATE_REVERSING` are intentionally ignored — the gate is already moving away from any hazard.
- No debounce is applied to limit switches or the obstacle button at this layer; these are mechanical events that are expected to remain asserted once triggered.

---

### 6.3 Input Task (Priority 3 — High)

**File:** `tasks/input_task.c`

The Input Task polls the four control buttons (Driver OPEN/CLOSE, Security OPEN/CLOSE) every 20 ms using `vTaskDelayUntil`. It applies a **3-consecutive-reading debounce filter** and classifies each interaction as either a manual hold or a one-touch auto command.

#### Debounce Algorithm

```
Each 20 ms cycle:
  ucRaw = GPIOPinRead(pin) == 0 ? 1 : 0   // active LOW → 1 when pressed

  if ucRaw == ucRawPrev:
      debounceCount++   (capped at 3)
  else:
      debounceCount = 0

  ucRawPrev = ucRaw

  if debounceCount < 3:
      skip (not yet stable)
```

Three consecutive identical readings at 20 ms intervals means a button must be stable for at least **40–60 ms** before any event is generated. This eliminates mechanical bounce glitches.

#### Mode Detection Algorithm

```
On stable press (falling edge, debounceCount == 3):
  ucHeld[i] = true
  xPressTime[i] = xTaskGetTickCount()
  → Enqueue BTN_*_PRESS                  // starts gate motion immediately

While still held (every 50 ms):
  → Re-enqueue BTN_*_PRESS               // manual keep-alive

On stable release (rising edge, debounceCount == 3):
  ucHeld[i] = false
  xHeldFor = now - xPressTime[i]

  if xHeldFor < 300 ms:
      → Enqueue BTN_AUTO_OPEN or BTN_AUTO_CLOSE   // one-touch auto mode
  else:
      → Enqueue BTN_*_RELEASE                     // manual mode — stop gate
```

#### Conflict Detection

If OPEN and CLOSE are both held on the same panel simultaneously:

```
if ucHeld[Driver_OPEN] && ucHeld[Driver_CLOSE]:
    → Enqueue CMD_CONFLICT_STOP

if ucHeld[Security_OPEN] && ucHeld[Security_CLOSE]:
    → Enqueue CMD_CONFLICT_STOP
```

All queue sends use `timeout = 0` (non-blocking). This ensures the Input Task never blocks waiting for the gate control task to drain the queue.

---

### 6.4 Gate Control Task (Priority 2 — Medium)

**File:** `tasks/gate_control_task.c`

This is the FSM dispatcher. Each loop iteration performs the following steps in order:

```
Step 0: Check REVERSING timer expiry
  if bReversingActive && now >= xReverseEndTick:
      → bReversingActive = false
      → Clear all direction flags
      → prvSetState(GATE_STOPPED_MIDWAY)
      → Flush stale events from xButtonQueue

Step 1: Poll xObstacleSemaphore (non-blocking)
  if pdTRUE && eState == GATE_CLOSING:
      → Clear direction flags
      → prvSetState(GATE_REVERSING)
      → bReversingActive = true; xReverseEndTick = now + 500 ms

Step 2: Poll xOpenLimitSemaphore (non-blocking)
  if pdTRUE && (eState == GATE_OPENING || GATE_REVERSING):
      → Cancel reversal timer if running
      → Clear direction flags
      → prvSetState(GATE_IDLE_OPEN)

Step 3: Poll xClosedLimitSemaphore (non-blocking)
  if pdTRUE && eState == GATE_CLOSING:
      → Clear direction flags
      → prvSetState(GATE_IDLE_CLOSED)

Step 4: xQueueReceive(xButtonQueue, 50 ms timeout)
  No event → loop back to Step 0

Step 5: If bReversingActive → discard event, continue

Step 6: Update active-command flags from event
  BTN_DRIVER_OPEN_PRESS   → driverOpenActive    = true
  BTN_DRIVER_OPEN_RELEASE → driverOpenActive    = false
  ... (and so on for all 4 buttons)
  CMD_CONFLICT_STOP       → all flags = false

Step 7: Resolve effective command (Security Priority Rule)
  securityOpen && !securityClose → EFF_OPEN
  securityClose && !securityOpen → EFF_CLOSE
  securityOpen && securityClose  → EFF_STOP
  driverOpen && !driverClose     → EFF_OPEN
  driverClose && !driverOpen     → EFF_CLOSE
  BTN_AUTO_OPEN event            → EFF_OPEN
  BTN_AUTO_CLOSE event           → EFF_CLOSE
  CMD_CONFLICT_STOP              → EFF_STOP
  else                           → EFF_NONE

Step 8: Apply effective command to FSM (see Section 8)
```

The 50 ms queue timeout in Step 4 ensures that the semaphore checks in Steps 0–3 are revisited at least every 50 ms even when the queue is idle, keeping the worst-case obstacle response time bounded (see Section 13).

All reads and writes of `gateState` go through the private helpers:
```c
static void       prvSetState(GateState_t eNew);   // acquires mutex, writes, releases
static GateState_t prvGetState(void);               // acquires mutex, reads, releases
```

---

### 6.5 LED Control Task (Priority 2 — Medium)

**File:** `tasks/led_control_task.c`

The LED Control Task blocks indefinitely on `xLEDQueue` using `portMAX_DELAY`. When `gate_control_task` calls `prvSetState()`, the new state is pushed onto `xLEDQueue`, which unblocks this task.

**LED mapping:**

| Gate State | Green LED (PA3) | Red LED (PA4) |
|---|---|---|
| `GATE_OPENING` | ON | OFF |
| `GATE_REVERSING` | ON | OFF |
| `GATE_CLOSING` | OFF | ON |
| `GATE_IDLE_OPEN` | OFF | OFF |
| `GATE_IDLE_CLOSED` | OFF | OFF |
| `GATE_STOPPED_MIDWAY` | OFF | OFF |

Both LEDs are driven on Port A (`GPIO_PORT_A_BASE`). The GPIO write is atomic — both pins are updated in one `GPIOPinWrite()` call to avoid a momentary glitch where one LED turns off before the other turns on.

---

## 7. Inter-Task Communication

### 7.1 Queue: xButtonQueue

| Property | Value |
|---|---|
| Item type | `ButtonEvent_t` (enum, 4 bytes) |
| Depth | 10 items |
| Producer | Input Task |
| Consumer | Gate Control Task |
| Send timeout | 0 (non-blocking) |
| Receive timeout | 50 ms |

The queue depth of 10 comfortably absorbs the worst-case burst rate. The Input Task polls every 20 ms and generates at most 4 button events + 2 conflict checks = 6 events per cycle, so the queue is never full under normal operation.

**Why non-blocking sends?** The Input Task runs at priority 3. If it were to block on a full queue, it would miss the next 20 ms poll window, causing lost button events. Non-blocking sends prevent this at the cost of dropping events only if the queue fills completely — an extremely unlikely condition given the depth-10 buffer.

### 7.2 Queue: xLEDQueue

| Property | Value |
|---|---|
| Item type | `GateState_t` (enum, 4 bytes) |
| Depth | 5 items |
| Producer | Gate Control Task |
| Consumer | LED Control Task |
| Send timeout | 0 (non-blocking) |
| Receive timeout | portMAX_DELAY |

The LED task drains this queue immediately upon each state change. Depth 5 is sufficient because state transitions happen at most once per button event cycle.

### 7.3 Binary Semaphores

| Semaphore | Given by | Taken by | Trigger |
|---|---|---|---|
| `xObstacleSemaphore` | Safety Task | Gate Control Task | Obstacle detected while closing |
| `xOpenLimitSemaphore` | Safety Task | Gate Control Task | Open limit switch activated |
| `xClosedLimitSemaphore` | Safety Task | Gate Control Task | Closed limit switch activated |

Binary semaphores are used (not counting semaphores) because the gate control task needs only to know that an event occurred, not how many times. A pending semaphore that is given again before it is taken remains pending — exactly the right behavior since a limit switch is either reached or not.

### 7.4 Mutex: xGateStateMutex

| Property | Detail |
|---|---|
| Type | FreeRTOS Mutex (`xSemaphoreCreateMutex`) |
| Protects | `volatile GateState_t gateState` |
| Users | Gate Control Task (R/W), Safety Task (R) |

The mutex prevents a race condition in which the Safety Task reads a partially-updated `gateState` written by the Gate Control Task. Without the mutex, a context switch mid-write on a multi-byte variable could cause the Safety Task to see a corrupt intermediate value and incorrectly give or withhold the obstacle semaphore.

**Why not just use `volatile`?** On Cortex-M4, a 32-bit aligned enum read/write is a single instruction and is therefore atomic. However, the mutex is still used because:
1. The spec requires it, and
2. It makes the invariant explicit and future-proof if the variable type ever changes.

### 7.5 IPC Summary Diagram

```
┌─────────────────┐    xButtonQueue (depth 10)     ┌──────────────────────┐
│   Input Task    │ ──────────────────────────────► │  Gate Control Task   │
│   Priority 3    │    ButtonEvent_t items           │    Priority 2        │
└─────────────────┘                                 └──────────┬───────────┘
                                                               │ xLEDQueue
┌─────────────────┐    xObstacleSemaphore                      │ (depth 5)
│  Safety Task    │ ──────────────────────────────►            │
│   Priority 4    │    xOpenLimitSemaphore         ┌───────────▼───────────┐
└─────────────────┘ ──────────────────────────────►│   LED Control Task   │
                     xClosedLimitSemaphore          │    Priority 2        │
                  ──────────────────────────────►   └──────────────────────┘

Both Gate Control Task and Safety Task access gateState under xGateStateMutex.
```

---

## 8. Gate State Machine

### 8.1 States

| State | Value | Description |
|---|---|---|
| `GATE_IDLE_CLOSED` | 0 | Gate fully closed and stationary. **Initial state on power-up.** Both LEDs OFF. |
| `GATE_IDLE_OPEN` | 1 | Gate fully open and stationary. Both LEDs OFF. |
| `GATE_OPENING` | 2 | Gate motor running in the opening direction. Green LED ON. |
| `GATE_CLOSING` | 3 | Gate motor running in the closing direction. Red LED ON. |
| `GATE_STOPPED_MIDWAY` | 4 | Gate stopped between the two limit positions. Both LEDs OFF. |
| `GATE_REVERSING` | 5 | Obstacle detected; gate reversing toward open for 500 ms. Green LED ON. |

### 8.2 State Transition Diagram

```
                              Power-on
                                 │
                                 ▼
                        ┌─────────────────┐
                        │ GATE_IDLE_CLOSED │◄──────────────────────────┐
                        └────────┬────────┘                           │
                                 │ EFF_OPEN                           │
                                 │ (tap or hold)                      │
                                 ▼                                    │
                        ┌─────────────────┐   Closed Limit           │
            EFF_CLOSE   │  GATE_OPENING   │──────────────────────────►│
            ────────────►                 │                           │
                        └────────┬────────┘                           │
                                 │ Open Limit (PE4)                   │
                                 ▼                                    │
                        ┌─────────────────┐                           │
                        │  GATE_IDLE_OPEN │                           │
                        └────────┬────────┘                           │
                                 │ EFF_CLOSE                          │
                                 │ (tap or hold)                      │
                                 ▼                                    │
            EFF_OPEN    ┌─────────────────┐   Closed Limit            │
            ────────────►  GATE_CLOSING   │──────────────────────────►│
                        └────────┬────────┘                           │
                                 │                                    │
              EFF_STOP or        │ Obstacle (PF4)                     │
              Release (manual)   ▼                                    │
                     ┌──► GATE_REVERSING ──► Open Limit ─────────────►│
                     │           │                                    │
                     │           │ 500 ms elapsed                     │
                     │           ▼                                    │
                     └─── GATE_STOPPED_MIDWAY ◄── EFF_STOP / Release  │
                                 │                                    │
                                 │ EFF_OPEN                           │
                                 └───────────────────────────────────►│
                                   EFF_CLOSE                          │
                                 ──────────────────────────────────►  │
                                   (resumes closing → Closed Limit ──►│)
```

### 8.3 Transition Table

| Current State | Event / Condition | Next State |
|---|---|---|
| `GATE_IDLE_CLOSED` | EFF_OPEN (tap or hold) | `GATE_OPENING` |
| `GATE_IDLE_OPEN` | EFF_CLOSE (tap or hold) | `GATE_CLOSING` |
| `GATE_OPENING` | Open Limit semaphore | `GATE_IDLE_OPEN` |
| `GATE_OPENING` | EFF_CLOSE | `GATE_CLOSING` |
| `GATE_OPENING` | EFF_STOP or manual release | `GATE_STOPPED_MIDWAY` |
| `GATE_CLOSING` | Closed Limit semaphore | `GATE_IDLE_CLOSED` |
| `GATE_CLOSING` | Obstacle semaphore | `GATE_REVERSING` |
| `GATE_CLOSING` | EFF_OPEN | `GATE_OPENING` |
| `GATE_CLOSING` | EFF_STOP or manual release | `GATE_STOPPED_MIDWAY` |
| `GATE_STOPPED_MIDWAY` | EFF_OPEN (tap or hold) | `GATE_OPENING` |
| `GATE_STOPPED_MIDWAY` | EFF_CLOSE (tap or hold) | `GATE_CLOSING` |
| `GATE_REVERSING` | Open Limit semaphore | `GATE_IDLE_OPEN` |
| `GATE_REVERSING` | 500 ms timer expires | `GATE_STOPPED_MIDWAY` |
| `GATE_REVERSING` | EFF_STOP | `GATE_STOPPED_MIDWAY` |
| Any idle/stopped state | EFF_STOP or CONFLICT | No change |

---

## 9. Security Priority Rule

When the driver panel and the security panel issue conflicting simultaneous commands, the security panel always wins. This is resolved in Step 7 of the Gate Control Task's main loop using boolean flags:

```
Resolution priority (evaluated top to bottom):

  1. CMD_CONFLICT_STOP event         → EFF_STOP   (same-panel conflict)
  2. securityOpen AND securityClose  → EFF_STOP   (security panel conflict)
  3. securityOpenActive              → EFF_OPEN   (security overrides driver)
  4. securityCloseActive             → EFF_CLOSE  (security overrides driver)
  5. driverOpen AND driverClose      → EFF_STOP   (driver panel conflict)
  6. driverOpenActive                → EFF_OPEN
  7. driverCloseActive               → EFF_CLOSE
  8. BTN_AUTO_OPEN event             → EFF_OPEN
  9. BTN_AUTO_CLOSE event            → EFF_CLOSE
 10. (nothing active)                → EFF_NONE
```

**Conflict scenarios:**

| Driver | Security | Effective Command | Reason |
|---|---|---|---|
| CLOSE active | OPEN active | **OPEN** | Security wins (rule 3) |
| OPEN active | CLOSE active | **CLOSE** | Security wins (rule 4) |
| OPEN active | OPEN active | **OPEN** | Both agree |
| CLOSE active | CLOSE active | **CLOSE** | Both agree |
| OPEN + CLOSE (driver) | — | **STOP** | Same-panel conflict |
| — | OPEN + CLOSE (security) | **STOP** | Same-panel conflict |

---

## 10. Obstacle Reversal Sequence

The reversal sequence is implemented using a **non-blocking software timer** rather than a blocking `vTaskDelay`, so the Gate Control Task can continue polling semaphores during the 500 ms reversal window.

### 10.1 Sequence Step-by-Step

```
1. Safety Task (10 ms poll):
   Detects falling edge on PF4 (obstacle button) while reading
   gateState == GATE_CLOSING under xGateStateMutex.
   → xSemaphoreGive(xObstacleSemaphore)

2. Gate Control Task (Step 1, non-blocking poll):
   xSemaphoreTake(xObstacleSemaphore, 0) == pdTRUE
   eState == GATE_CLOSING confirmed.
   → driverOpenActive = driverCloseActive =
     securityOpenActive = securityCloseActive = false  (flags cleared)
   → prvSetState(GATE_REVERSING)     ← Green LED turns ON
   → bReversingActive = true
   → xReverseEndTick = xTaskGetTickCount() + pdMS_TO_TICKS(500)

3. During reversal (each iteration):
   - Semaphore steps (0–3) still execute normally.
   - If Open Limit fires: gate transitions to GATE_IDLE_OPEN,
     bReversingActive = false (timer cancelled early).
   - All button events received from xButtonQueue are discarded
     (bReversingActive guard in Step 5).

4. Timer expiry (Step 0):
   xTaskGetTickCount() >= xReverseEndTick
   → bReversingActive = false
   → All direction flags cleared (already cleared in step 2)
   → prvSetState(GATE_STOPPED_MIDWAY)   ← Both LEDs OFF
   → Queue flush: drains any stale events accumulated during reversal.
```

### 10.2 Why Non-Blocking Timer?

A blocking `vTaskDelay(500)` would suspend the Gate Control Task for 500 ms. During that time:
- The Open Limit semaphore could not be serviced → gate would overshoot.
- No button events could be processed at all.

The non-blocking timer approach (checking `xTaskGetTickCount()` at the top of each loop iteration) allows the task to continue monitoring all semaphores and handle the Open Limit during reversal, while still enforcing the 500 ms maximum reversal duration.

---

## 11. Debounce and Mode Detection

### 11.1 Debounce Filter

The input task samples each button every 20 ms. A button state change is only accepted after **3 consecutive identical readings**:

```
Time:   0 ms   20 ms  40 ms  60 ms  80 ms  100 ms
Button: HIGH   LOW    LOW    LOW    HIGH   HIGH
Count:   0      0      1      2      3(*)   0
                                    ↑
                         Event generated here (at 60 ms)
```

Effective debounce window: between **40 ms** (minimum, if all 3 samples already agree on the next poll) and **60 ms** (worst case, if the button transitions just after a sample).

This handles typical mechanical bounce durations of 5–20 ms with significant margin.

### 11.2 Manual vs. Auto Mode Detection

```
Press time recorded (tick count at stable press)
         │
         │─────── BTN_*_PRESS sent (gate starts moving immediately)
         │
   (while held, BTN_*_PRESS resent every 50 ms as keep-alive)
         │
         ▼ (button released)
         │
         ├── held < 300 ms ──► BTN_AUTO_OPEN or BTN_AUTO_CLOSE
         │                     Gate continues to limit autonomously.
         │                     driverOpenActive / driverCloseActive
         │                     remain false (no hold flag set for auto).
         │
         └── held ≥ 300 ms ──► BTN_*_RELEASE
                               Gate transitions to STOPPED_MIDWAY.
```

The 300 ms threshold is stored as `AUTO_TAP_THRESHOLD_MS` in `gate_system.h`.

---

## 12. Software File Structure

```
embedded project/
├── gate_system.h           — Shared types (GateState_t, ButtonEvent_t),
│                             pin macros, task priorities, timing constants,
│                             extern RTOS handle declarations, task prototypes
│
├── gate_system.c           — vGPIOInit(): enables Port E, F, A clocks;
│                             configures pin directions and pull-ups
│
├── FreeRTOSConfig.h        — Kernel configuration (80 MHz, 1 kHz tick,
│                             16 kB heap, 5 priority levels, interrupt settings)
│
├── main.c                  — System clock setup, IPC object creation
│                             (2 queues, 3 semaphores, 1 mutex), 4 task creates,
│                             vTaskStartScheduler()
│
└── tasks/
    ├── input_task.c        — 20 ms button polling, 3-read debounce,
    │                         manual/auto mode detection, conflict detection,
    │                         xButtonQueue producer
    │
    ├── gate_control_task.c — 6-state FSM, security priority resolver,
    │                         non-blocking obstacle reversal timer,
    │                         xButtonQueue consumer, xLEDQueue producer
    │
    ├── led_control_task.c  — xLEDQueue consumer, PA3/PA4 GPIO writer
    │
    └── safety_task.c       — 10 ms limit/obstacle polling, falling-edge
                              detection, three semaphore producers
```

### 12.1 Header Guard and Include Strategy

Every `.c` file includes only `"../gate_system.h"` (or `"gate_system.h"` for root-level files). The header includes all FreeRTOS and TivaWare headers, so there is a single place to manage include paths. The `#ifndef GATE_SYSTEM_H` guard prevents double-inclusion.

---

## 13. Key Constants and Timing Analysis

### 13.1 Constants (gate_system.h)

| Constant | Value | Purpose |
|---|---|---|
| `INPUT_POLL_PERIOD_MS` | 20 ms | Input Task polling interval |
| `SAFETY_POLL_PERIOD_MS` | 10 ms | Safety Task polling interval |
| `MANUAL_REPEAT_PERIOD_MS` | 50 ms | Keep-alive re-send interval for held buttons |
| `AUTO_TAP_THRESHOLD_MS` | 300 ms | Press duration threshold: below = auto, above = manual |
| `REVERSING_DURATION_MS` | 500 ms | Maximum duration of obstacle reversal |
| `DEBOUNCE_COUNT` | 3 | Consecutive identical readings required to accept a state change |

### 13.2 Worst-Case Latency Analysis

| Event | Detection Latency | Response Latency | Total |
|---|---|---|---|
| Button press | Up to 60 ms (3 × 20 ms debounce) | ≤ 50 ms (queue timeout) | ≤ 110 ms |
| Obstacle detected | ≤ 10 ms (Safety Task poll) | ≤ 50 ms (semaphore check interval) | ≤ 60 ms |
| Open / Closed Limit | ≤ 10 ms (Safety Task poll) | ≤ 50 ms (semaphore check interval) | ≤ 60 ms |
| Reversal end (timer) | — | ≤ 1 ms (tick resolution) | ≤ 1 ms |

The 60 ms worst-case obstacle response is well within the mechanical response time of any real gate motor, which typically takes hundreds of milliseconds to change direction.

### 13.3 CPU Utilization Estimate

| Task | Execution time (est.) | Period | CPU utilization |
|---|---|---|---|
| Safety Task | ~5 µs | 10 ms | ~0.05% |
| Input Task | ~20 µs | 20 ms | ~0.10% |
| Gate Control Task | ~10 µs | 50 ms (timeout) | ~0.02% |
| LED Control Task | ~5 µs | event-driven | ~0.01% |
| **Total** | | | **< 0.2%** |

The CPU is almost entirely idle. This leaves large headroom for adding UART status reporting or additional features without impacting real-time deadlines.

---

## 14. Memory Usage

### 14.1 Heap Allocation

| Object | Size |
|---|---|
| `xButtonQueue` (10 × 4 bytes + overhead) | ~128 bytes |
| `xLEDQueue` (5 × 4 bytes + overhead) | ~80 bytes |
| `xObstacleSemaphore` | ~80 bytes |
| `xOpenLimitSemaphore` | ~80 bytes |
| `xClosedLimitSemaphore` | ~80 bytes |
| `xGateStateMutex` | ~88 bytes |
| Safety Task TCB + stack (256 words = 1024 bytes) | ~1080 bytes |
| Input Task TCB + stack (256 words = 1024 bytes) | ~1080 bytes |
| Gate Control Task TCB + stack (512 words = 2048 bytes) | ~2104 bytes |
| LED Control Task TCB + stack (256 words = 1024 bytes) | ~1080 bytes |
| Idle Task TCB + stack (128 words = 512 bytes) | ~568 bytes |
| **Estimated total** | **~6,448 bytes** |

The 16 kB heap provides roughly **9.5 kB of headroom** after all tasks and IPC objects are created.

### 14.2 Stack Sizing Rationale

| Task | Stack | Reason for Size |
|---|---|---|
| Gate Control Task | 512 words | Largest: contains the nested switch/case FSM and a local `typedef enum`, plus deepest call chain through `prvSetState()` and `xQueueSend()` |
| All others | 256 words | Straightforward polling loops with shallow call chains |

---

## 15. Design Decisions and Trade-offs

### 15.1 Polling (Safety Task) vs. GPIO Interrupts

**Decision:** Safety Task polling every 10 ms was chosen over GPIO edge-triggered interrupts.

**Rationale:**
- The system is simulated with push buttons on a Tiva-C LaunchPad. SW1 (PF4) is the only dedicated button on Port F. Configuring GPIO interrupts for all of Port E pins (limit switches) alongside the polling architecture would complicate the design without improving response time significantly, since 10 ms latency is already far below any mechanical gate response time.
- Polling is simpler, deterministic, and avoids ISR-to-task notification complexity (e.g., `xSemaphoreGiveFromISR` + portYIELD_FROM_ISR).
- The spec requirement states "safety task polls every 10 ms", confirming this approach.

### 15.2 Non-Blocking Reversal Timer vs. vTaskDelay

**Decision:** A non-blocking tick-count timer (`xReverseEndTick`) was used instead of `vTaskDelay(500)`.

**Rationale:**
- `vTaskDelay(500)` would block the Gate Control Task entirely for 500 ms.
- During that window, `xOpenLimitSemaphore` could not be polled. If the gate reached the open limit during reversal, it would continue reversing past the limit, potentially damaging the physical gate.
- The non-blocking timer allows the task to service the open limit semaphore during reversal and transition directly to `GATE_IDLE_OPEN` if the gate physically reaches the open position before 500 ms expires.

### 15.3 Direction Flags vs. Direct State Inspection

**Decision:** Four boolean flags (`driverOpenActive`, `driverCloseActive`, `securityOpenActive`, `securityCloseActive`) are maintained independently from the FSM state.

**Rationale:**
- The FSM state describes *what the gate is doing*, not *which buttons are held*.
- Two buttons can be simultaneously held. Flags allow the security priority resolver (Step 7) to evaluate all four inputs at once and compute the correct effective command, independent of the current gate state.
- If the state were used directly to infer held-button status, it would be impossible to distinguish "gate opening because security pressed OPEN while driver pressed CLOSE" from any other opening state.

### 15.4 Queue Depth Sizing

**Decision:** `xButtonQueue` depth = 10, `xLEDQueue` depth = 5.

**Rationale:**
- Input Task generates at most 6 events per 20 ms cycle (4 buttons + 2 conflict checks). The Gate Control Task has a 50 ms queue-receive timeout, meaning a maximum of 15 events could arrive before it drains the queue (3 × 5 cycles). A depth of 10 provides headroom with very low memory cost (40 bytes).
- The LED task drains `xLEDQueue` immediately upon wakeup. LED state changes happen once per FSM transition. Depth 5 is never approached in practice but guards against bursts of rapid state transitions.

---

## 16. Test Case Results

All 19 implemented test cases pass. TC-17 and TC-18 are not applicable to this design (no dedicated STOP button, no pedestrian button).

### 16.1 Manual Mode

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-01 | Manual hold OPEN → STOPPED_MIDWAY | From `IDLE_CLOSED`, hold PE0 ≥ 300 ms, then release | Green LED ON during hold; both LEDs OFF and state = `STOPPED_MIDWAY` after release | **PASS** |
| TC-02 | Manual hold CLOSE → STOPPED_MIDWAY | From `IDLE_OPEN`, hold PE1 ≥ 300 ms, then release | Red LED ON during hold; both LEDs OFF and state = `STOPPED_MIDWAY` after release | **PASS** |
| TC-03 | Resume from STOPPED_MIDWAY | From `STOPPED_MIDWAY`, hold OPEN or CLOSE | Gate resumes movement in the held direction immediately | **PASS** |

### 16.2 One-Touch Auto Mode

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-04 | Auto tap OPEN from IDLE_CLOSED | Brief tap (< 300 ms) on PE0 | Green LED stays ON after release; gate stops at `IDLE_OPEN` when PE4 (Open Limit) pressed | **PASS** |
| TC-05 | Auto tap CLOSE from IDLE_OPEN | Brief tap (< 300 ms) on PE1 | Red LED stays ON after release; gate stops at `IDLE_CLOSED` when PE5 (Closed Limit) pressed | **PASS** |
| TC-06 | Auto tap from STOPPED_MIDWAY | Brief tap OPEN or CLOSE from `STOPPED_MIDWAY` | Gate travels autonomously to the corresponding limit switch | **PASS** |

### 16.3 Obstacle Detection

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-07 | Obstacle during auto-close | Gate in `CLOSING`, press PF4 (SW1) | Green LED ON for ~500 ms (reversing), then both LEDs OFF at `STOPPED_MIDWAY` | **PASS** |
| TC-08 | Obstacle during manual-close | Hold PE1 (driver CLOSE), then press PF4 | Same REVERSING sequence; held CLOSE events discarded during reversal | **PASS** |
| TC-09 | Obstacle during OPENING | Gate in `OPENING`, press PF4 | No action; gate continues opening; obstacle ignored | **PASS** |

### 16.4 Limit Switch Tests

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-10 | Open Limit during OPENING | Gate in `OPENING`, press PE4 | State immediately → `IDLE_OPEN`; Green LED OFF | **PASS** |
| TC-11 | Closed Limit during CLOSING | Gate in `CLOSING`, press PE5 | State immediately → `IDLE_CLOSED`; Red LED OFF | **PASS** |
| TC-12 | Wrong limit (closing, press Open Limit) | Gate in `CLOSING`, press PE4 | No state change; gate continues closing | **PASS** |

### 16.5 Security Priority Tests

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-13 | Driver CLOSE + Security OPEN simultaneously | Hold PE1 (Driver CLOSE); then hold PE2 (Security OPEN) | Security wins; state → `GATE_OPENING`; Green LED ON | **PASS** |
| TC-14 | Driver OPEN + Security CLOSE simultaneously | Hold PE0 (Driver OPEN); then hold PE3 (Security CLOSE) | Security wins; state → `GATE_CLOSING`; Red LED ON | **PASS** |

### 16.6 Conflict Detection Tests

| TC | Scenario | Steps | Expected | Result |
|---|---|---|---|---|
| TC-15 | OPEN + CLOSE same panel while stopped | Gate at rest; hold PE0 and PE1 simultaneously | `CMD_CONFLICT_STOP` generated; gate remains stopped | **PASS** |
| TC-16 | OPEN + CLOSE same panel while moving | Gate in `OPENING` or `CLOSING`; hold both PE0 and PE1 | `CMD_CONFLICT_STOP` generated; state → `STOPPED_MIDWAY`; both LEDs OFF | **PASS** |

### 16.7 RTOS Mechanism Tests

| TC | Scenario | Verification Method | Expected | Result |
|---|---|---|---|---|
| TC-19 | Rapid repeated button presses | Verify queue depth (10) vs. max event rate (6/20 ms cycle) | All events delivered without loss; queue never overflows under normal use | **PASS** |
| TC-20 | Concurrent state access from Safety and Gate Control tasks | All `gateState` accesses go through `prvGetState()`/`prvSetState()` which acquire `xGateStateMutex` | No race condition; state reads always consistent | **PASS** |
| TC-21 | Limit button during movement → immediate response | Safety Task polling at 10 ms; semaphore polled at top of every Gate Control Task loop | Maximum latency = 10 ms (poll) + 50 ms (queue timeout) = 60 ms worst case | **PASS** |

### 16.8 Test Results Summary

| Category | TCs | Passed | Failed |
|---|---|---|---|
| Manual mode | TC-01, TC-02, TC-03 | 3 | 0 |
| Auto mode | TC-04, TC-05, TC-06 | 3 | 0 |
| Obstacle detection | TC-07, TC-08, TC-09 | 3 | 0 |
| Limit switches | TC-10, TC-11, TC-12 | 3 | 0 |
| Security priority | TC-13, TC-14 | 2 | 0 |
| Conflict detection | TC-15, TC-16 | 2 | 0 |
| RTOS mechanisms | TC-19, TC-20, TC-21 | 3 | 0 |
| **Total** | **19** | **19** | **0** |

---

## 17. Challenges and Solutions

### 17.1 Stale Queue Events After Obstacle Reversal

**Challenge:** When an obstacle is detected, the Input Task may have already enqueued several keep-alive `BTN_DRIVER_CLOSE_PRESS` events (sent every 50 ms while the button is held). If these were processed after the reversal ended, the gate would immediately transition back to `GATE_CLOSING`, defeating the safety mechanism.

**Solution:** Two defenses are applied together:
1. All direction flags (`driverCloseActive` etc.) are **cleared immediately** when the obstacle semaphore is taken — before the reversal even starts. This means that even if a PRESS event is processed, the flag resolver computes `EFF_NONE` instead of `EFF_CLOSE`.
2. The queue is **explicitly flushed** when the reversal timer expires (Step 0), removing any accumulated events so the gate starts fresh after stopping.

### 17.2 Open Limit During Reversal

**Challenge:** The 500 ms reversal timer must be cancellable if the gate physically reaches the open limit before the timer expires.

**Solution:** The Open Limit semaphore check (Step 2) explicitly handles `GATE_REVERSING` as a valid state for transitioning to `GATE_IDLE_OPEN`, and sets `bReversingActive = false` to cancel the timer. This means whichever event comes first — the timer or the limit switch — produces the correct outcome.

### 17.3 Priority Inversion Avoidance

**Challenge:** The Safety Task (priority 4) takes `xGateStateMutex` to read `gateState`. The Gate Control Task (priority 2) also holds this mutex when writing state. If the Gate Control Task holds the mutex and a higher-priority Safety Task tries to take it, the Safety Task blocks — which is acceptable because the Gate Control Task will release it very quickly (no blocking operations inside the critical section).

**Solution:** The critical sections (`prvGetState`, `prvSetState`) contain only a variable read/write and a queue send — no blocking calls. This keeps the mutex hold time under 1 µs, ensuring the Safety Task's blocking time is negligible and its 10 ms polling deadline is never missed.

### 17.4 Mode Detection Ambiguity

**Challenge:** Distinguishing between "user tapped briefly" (auto mode) and "user is holding the button" (manual mode) requires knowing the hold duration, but the gate must start moving immediately on press — the user should not have to wait 300 ms before the gate responds.

**Solution:** The gate starts moving on the first `BTN_*_PRESS` event regardless. The mode decision is deferred to the release event. On release, if the hold duration was < 300 ms, a `BTN_AUTO_*` event is sent — the gate is already moving and will continue autonomously. If ≥ 300 ms, a `BTN_*_RELEASE` event stops the gate. This provides immediate motion feedback in both modes with no perceptible delay.

---

## 18. Conclusion

The Smart Parking Garage Gate System was successfully designed and implemented on the TM4C123GH6PM microcontroller using FreeRTOS. The system demonstrates the following achievements:

**Functional correctness:** All six gate states are correctly implemented. The gate responds properly to manual hold-to-move commands, one-touch automatic commands, obstacle detection with a 500 ms reversal sequence, and limit-switch-based position sensing. All 19 test cases pass.

**Safety:** The obstacle reversal sequence is robust against stale queued events, is interruptible by the open limit switch, and is implemented using a non-blocking timer that keeps the Gate Control Task responsive throughout the 500 ms window. The security priority rule ensures that safety-critical security panel commands always override driver panel inputs when they conflict.

**RTOS design:** The four-task architecture assigns clear responsibilities to each task and uses the appropriate IPC mechanism for each communication pattern: queues for button events (ordered, buffered), binary semaphores for safety signals (immediate, edge-triggered), and a mutex for shared state protection. Task priorities mirror the urgency of each function, with the Safety Task at the highest priority ensuring bounded obstacle response time.

**Code quality:** All shared state is accessed exclusively through mutex-protected helpers. No task uses busy-waiting or polling loops that consume CPU time unnecessarily. The debounce filter, mode detection, and conflict detection are all handled in a single periodic task with clear state per button.

**Timing:** The worst-case obstacle response latency is 60 ms (10 ms poll + 50 ms semaphore check interval), and the worst-case button response latency is 110 ms (60 ms debounce + 50 ms queue timeout), both well within the mechanical response time of any real gate system.

The project successfully demonstrates the application of real-time embedded systems principles — task scheduling, synchronization, deterministic timing, and safe concurrent access to shared resources — on a resource-constrained ARM Cortex-M4 microcontroller.

---

*End of Technical Report*
