# Demo Video Recording Guide
## Smart Parking Garage Gate System — CSE323

**Max duration: 8 minutes**
**Required: Voice-over explanation during the entire demo**

---

## Before You Start Recording

- Make sure the board is powered and the code is flashed.
- Check that all buttons are wired correctly (PE0–PE5 for control/limit, PF4 for obstacle, PA3/PA4 for LEDs).
- Have a second person ready to press buttons if needed (limit buttons + control buttons at the same time).
- Use a screen recorder (like OBS) if using a simulator, or point a camera directly at the board LEDs and buttons.
- Keep the board well-lit so the Green and Red LEDs are clearly visible.

---

## Video Script & Demo Order

Follow this exact order. It covers all test cases in a logical flow.

---

### [00:00 – 00:30] Introduction

**Say:**
> "This is our Smart Parking Garage Gate System built on the TM4C123GH6PM Tiva-C microcontroller running FreeRTOS.
> The system uses four tasks: a Safety Task at the highest priority, an Input Task, a Gate Control Task, and an LED Control Task.
> We use queues for button events, binary semaphores for limit and obstacle signals, and a mutex to protect the shared gate state.
> The gate starts in the IDLE CLOSED state."

---

### [00:30 – 02:00] Section 1: Manual Mode (TC-01, TC-02, TC-03)

**TC-01 — Manual OPEN, release before limit**

**Say:**
> "TC-01: Manual open mode. I will hold the Driver OPEN button. The Green LED should turn ON immediately because the gate is opening. Now I release the button before pressing the Open Limit — the gate should stop in STOPPED MIDWAY."

*Action: Hold Driver OPEN (PE0) for about 2 seconds → Green LED ON. Release → both LEDs OFF.*

**Say:**
> "The gate stopped mid-travel as expected."

---

**TC-02 — Manual CLOSE, release before limit**

**Say:**
> "TC-02: Manual close mode from STOPPED MIDWAY. I hold the Driver CLOSE button — Red LED turns ON. I release before reaching the closed limit — gate stops again in STOPPED MIDWAY."

*Action: Hold Driver CLOSE (PE1) → Red LED ON. Release → both LEDs OFF.*

---

**TC-03 — Manual from STOPPED MIDWAY in both directions**

**Say:**
> "TC-03: Confirming manual control works from STOPPED MIDWAY. I hold OPEN again — Green LED ON — then release. Then hold CLOSE — Red LED ON — then release. Both directions work correctly from mid-position."

*Action: Hold OPEN briefly, release. Hold CLOSE briefly, release.*

---

### [02:00 – 03:15] Section 2: One-Touch Auto Mode (TC-04, TC-05, TC-06)

**TC-04 — Auto OPEN from IDLE CLOSED**

*First bring gate to IDLE CLOSED: hold CLOSE until you press the Closed Limit button.*

**Say:**
> "TC-04: Starting from IDLE CLOSED. I give the Driver OPEN button a brief tap — under 300 milliseconds. The Green LED turns ON and stays ON after I release, because the gate is now in auto-open mode. I now press the Open Limit button to simulate the gate reaching fully open."

*Action: Tap Driver OPEN (PE0) quickly → Green LED stays ON. Press Open Limit (PE4) → both LEDs OFF.*

**Say:**
> "Gate reached IDLE OPEN."

---

**TC-05 — Auto CLOSE from IDLE OPEN**

**Say:**
> "TC-05: From IDLE OPEN, I give a brief tap to Driver CLOSE. Red LED turns ON and stays ON. I press the Closed Limit button to simulate the gate fully closing."

*Action: Tap Driver CLOSE (PE1) → Red LED stays ON. Press Closed Limit (PE5) → both LEDs OFF.*

---

**TC-06 — Auto from STOPPED MIDWAY**

*First stop gate mid-travel (TC-01 result).*

**Say:**
> "TC-06: From STOPPED MIDWAY, a brief tap on Driver OPEN — the gate auto-opens until the Open Limit is pressed."

*Action: Tap OPEN → Green LED ON. Press Open Limit → OFF.*

---

### [03:15 – 04:30] Section 3: Obstacle Detection (TC-07, TC-08, TC-09)

**TC-07 — Obstacle during auto-closing**

*Start from IDLE OPEN.*

**Say:**
> "TC-07: Primary safety test. I tap Driver CLOSE — Red LED ON, gate is auto-closing. Now I press the Obstacle button — this simulates detecting an object under the gate."

*Action: Tap CLOSE → Red LED ON. Press Obstacle (PF4/SW1).*

**Say:**
> "The gate immediately stopped and reversed — Green LED is now ON. It will reverse for 500 milliseconds, then stop in STOPPED MIDWAY."

*Wait 500 ms → both LEDs OFF.*

**Say:**
> "Reversal complete. Gate is in STOPPED MIDWAY."

---

**TC-08 — Obstacle overrides held CLOSE**

**Say:**
> "TC-08: I hold the CLOSE button manually — Red LED ON. While holding, I press the Obstacle button. The obstacle still triggers the reversal sequence, overriding the held CLOSE command."

*Action: Hold CLOSE → Red LED ON. Press Obstacle → Green LED ON (reversing). Wait → both OFF.*

---

**TC-09 — Obstacle ignored during OPENING**

**Say:**
> "TC-09: Now I tap OPEN — gate is opening, Green LED ON. I press the Obstacle button. Nothing should happen because obstacle detection only applies during closing."

*Action: Tap OPEN → Green LED ON. Press Obstacle → no change. Press Open Limit to stop.*

**Say:**
> "Gate continued opening normally. Obstacle was correctly ignored."

---

### [04:30 – 05:30] Section 4: Limit Button Tests (TC-10, TC-11, TC-12)

**TC-10 — Open Limit stops gate during OPENING**

**Say:**
> "TC-10: Gate is opening — Green LED ON. I press the Open Limit button immediately."

*Action: Tap OPEN → Green LED ON. Immediately press Open Limit (PE4) → both OFF.*

**Say:**
> "Gate transitioned to IDLE OPEN as soon as the limit was hit."

---

**TC-11 — Closed Limit stops gate during CLOSING**

**Say:**
> "TC-11: Gate is closing — Red LED ON. I press the Closed Limit immediately."

*Action: Tap CLOSE → Red LED ON. Press Closed Limit (PE5) → both OFF.*

---

**TC-12 — Wrong limit has no effect**

**Say:**
> "TC-12: Gate is opening — Green LED ON. I press the Closed Limit button, which is the wrong limit for this direction. Nothing should happen."

*Action: Tap OPEN → Green LED ON. Press Closed Limit (PE5) → LED stays ON. Press Open Limit to finish.*

**Say:**
> "Correct — wrong limit was ignored. Gate continued until the correct limit."

---

### [05:30 – 06:30] Section 5: Security Priority (TC-13, TC-14)

**TC-13 — Security OPEN overrides Driver CLOSE**

*Gate in IDLE CLOSED.*

**Say:**
> "TC-13: Security priority test. I press Driver CLOSE and Security OPEN at the same time. The security command should win — gate should open."

*Action: Press Driver CLOSE (PE1) and Security OPEN (PE2) simultaneously → Green LED ON.*

**Say:**
> "Green LED is ON — gate is opening. Security OPEN won over Driver CLOSE."

*Press Open Limit to stop.*

---

**TC-14 — Security CLOSE overrides Driver OPEN**

*Gate in IDLE OPEN.*

**Say:**
> "TC-14: I press Driver OPEN and Security CLOSE simultaneously. Security CLOSE should win — gate should close."

*Action: Press Driver OPEN (PE0) and Security CLOSE (PE3) simultaneously → Red LED ON.*

**Say:**
> "Red LED is ON — Security CLOSE won. Gate is closing."

*Press Closed Limit to finish.*

---

### [06:30 – 07:30] Section 6: Conflict Inputs (TC-15, TC-16)

**TC-15 — OPEN + CLOSE same panel while stopped**

**Say:**
> "TC-15: Gate is in STOPPED MIDWAY. I press both Driver OPEN and Driver CLOSE at the same time. Gate should stay stopped safely."

*Action: Press PE0 and PE1 together → both LEDs remain OFF.*

**Say:**
> "No movement. Conflicting input correctly results in a safe stop."

---

**TC-16 — OPEN + CLOSE same panel while moving**

**Say:**
> "TC-16: Gate is opening — Green LED ON. While it is moving I press both OPEN and CLOSE together."

*Action: Tap OPEN → Green LED ON. Then press PE0 and PE1 together → both LEDs OFF immediately.*

**Say:**
> "Gate stopped immediately. Moving gate stops safely on conflicting input."

---

### [07:30 – 08:00] Section 7: RTOS Mechanism Confirmation (TC-19, TC-20, TC-21)

**TC-19 — Queue delivers events without loss**

**Say:**
> "TC-19: I rapidly tap the OPEN button multiple times. Each tap should be queued and processed — the gate should respond to every press without dropping events."

*Action: Tap OPEN rapidly several times. Gate should respond each time.*

---

**TC-20 — Mutex protects shared state**

**Say:**
> "TC-20: The gate state variable is always accessed under a mutex in both the Gate Control Task and the Safety Task. This is enforced in code through prvGetState and prvSetState functions which always acquire xGateStateMutex before reading or writing."

*No physical action needed — explain the code.*

---

**TC-21 — Semaphores signal limits correctly**

**Say:**
> "TC-21: The Safety Task gives a binary semaphore the moment a limit button is pressed. The Gate Control Task non-blocking polls these semaphores every iteration, ensuring immediate response. We saw this in TC-10 and TC-11 where the gate stopped the instant the limit was hit."

---

### [08:00] Closing

**Say:**
> "This concludes the demo. All test cases from TC-01 to TC-21 have been demonstrated. The system correctly implements manual mode, auto mode, obstacle safety, limit control, security priority, conflict detection, and all required RTOS mechanisms."

---

## Quick Button Reference Card

| Button | Pin | Used in |
|---|---|---|
| Driver OPEN | PE0 | TC-01, TC-03, TC-04, TC-06, TC-09, TC-13, TC-15, TC-16 |
| Driver CLOSE | PE1 | TC-02, TC-03, TC-05, TC-08, TC-14, TC-15, TC-16 |
| Security OPEN | PE2 | TC-13 |
| Security CLOSE | PE3 | TC-14 |
| Open Limit | PE4 | TC-04, TC-06, TC-10, TC-12, TC-21 |
| Closed Limit | PE5 | TC-05, TC-11, TC-12, TC-21 |
| Obstacle (SW1) | PF4 | TC-07, TC-08, TC-09 |

---

## Recording Tips

- Record in one continuous take if possible — cuts look unprofessional.
- Keep your hand out of the way of the LEDs so they are always visible to the camera.
- Announce each test case number before performing it: "TC-07..."
- If you make a mistake, pause, say "let me reset", bring the gate to a known state (IDLE CLOSED), and redo that test case.
- For TC-13 and TC-14 where two buttons must be pressed simultaneously, practice with a partner beforehand.
- Total estimated demo time at this pace: approximately 7–7.5 minutes.
