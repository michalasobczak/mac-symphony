# 0001 — CPU plays a melody through coil whine

Status: delivered · Depends on: — · Unblocks: 0002, 0003

## 1. TL;DR
Every CPU core switches between full SIMD load and sleep in the rhythm of a note, all locked to one
shared clock. The current pulses make the power rails audibly whine at the note's pitch, so the Mac
plays *Ode to Joy* with no speaker. This was confirmed by ear on a MacBook Pro M1 Pro.

## 2. Abstract
The owner asked for a program that makes the CPU oscillate so that a sound comes physically out of
the machine. Coil whine is the known mechanism: the inductors and ceramic capacitors in power delivery
vibrate when the load current changes at audio frequency. A user-space program cannot touch voltages
or clocks, but it can decide when the cores work and when they idle, and that is enough to shape the
current.

Two choices mattered:
- **Shared clock.** Each worker computes the note phase from `mach_absolute_time()`, so the cores
  pulse together and their pulses add up instead of blurring.
- **Deep idle.** The first version spun on `isb` in the low phase, which nobody heard. Real sleep with
  `wfe` (about 1.3 µs per instruction in user space) gives a much larger current swing.

## 3. Objective
**Goals**
- A single C program, `cpu_sing`, that plays a melody by modulating CPU load.
- Pitch accurate to the note frequency; rests between notes for articulation.
- Ctrl+C stops it cleanly.

**Out of scope**
- Any privileged access (no `sudo`, no `powermetrics`, no kernel extensions).
- Machines other than Apple Silicon.

**Success criteria**
- The melody is audible near the keyboard on the owner's M1 Pro.
- The build has no warnings with `-Wall -Wextra`.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `cpu_sing.c`: workers, shared-clock gate, melody | system | exists |
| Charger plugged in, battery not charging (held at 80%) | environment | exists |

## 5. Functional Domain Changes
**Current state:** an empty project folder.

**Target state:**
- `ncpu` worker threads at `QOS_CLASS_USER_INTERACTIVE` (one fewer when the GPU conductor runs, see 0002).
- In the high half of each period a worker runs 64 × 8 NEON `vfmaq_f32` (~150 ns), then checks the phase again.
- In the low half it executes `wfe`.
- Between notes (`freq = 0`) workers `usleep`, so the Mac is truly idle.

**Rules:**
- Duty cycle 0.5.
- Notes are semitones from A4 = 440 Hz, shifted by `OCTAVE`.

## 6. Critical Path
1. Load/idle modulation on all cores → 2. tone and sweep experiments → 3. deeper idle with `wfe` →
4. listening tests to find the loudest range → 5. fix the range in code, drop the experiment modes.

**Completion condition:** the owner hears the melody with `./cpu_sing`.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Integration | Builds with no warnings | `tests/smoke.sh` | 0002 |
| G2 | Integration | Starts, prints the banner, stops on SIGINT with exit code 0 | `tests/smoke.sh` | — |
| G3 | Manual | The tone is audible near the keyboard | owner listening test: passed 2026-12-07 | 0003 |
| G4 | Manual | One octave is clearly loudest | 12-step announced listening test: `-o 3` won | 0003 |

## 8. Expected Outcome
`./cpu_sing` plays *Ode to Joy* in C7–G7 (2093–3136 Hz), audible with an ear to the keyboard.

## 9. Additional Information
**Findings (experiments, 2026-12-07, MacBook Pro M1 Pro, charger attached, battery held at 80%):**
- With an `isb` spin as idle, the owner heard nothing.
- With `wfe` as idle, the 100–6000 Hz sweep was audible.
- In the announced 12-step test (100 Hz – 5 kHz, duty 0.2/0.5/0.8, with and without GPU), octave
  shift 3 (~2–3 kHz) was the owner's pick.
- The `tone` and `sweep` modes and the command-line options were removed afterwards at the owner's
  request; the findings are kept here.

**Technical debt:** `DUTY` is a compile-time constant. The octave was one too, until
[0004](0004-octave-option.md) brought back `-o`.
