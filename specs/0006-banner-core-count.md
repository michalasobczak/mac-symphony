# 0006 — Banner shows every busy core

Status: delivered · Depends on: 0002, 0003 · Unblocks: —

## 1. TL;DR
With the GPU in use, the banner said "9 CPU cores" on a 10-core M1 Pro. It printed the number of
worker threads and left out the conductor thread, which also keeps a core busy. The banner now shows
every core the program occupies.

## 2. Abstract
The owner asked to check that the program counts the computer's cores correctly. The count itself is
right: `hw.ncpu` returns 10 on the M1 Pro (8 Performance + 2 Efficiency; no SMT, so logical =
physical = active = 10). But `show_banner` received `nworkers`, which is `ncpu − 1` when the GPU is in
use (0002), because one core runs the GPU conductor. The conductor spins (`isb`) the whole time, so
all 10 cores take part. The "Ensemble" line undercounted by one.

## 3. Objective
**Goals**
- "Ensemble" shows workers plus the conductor, i.e. `hw.ncpu` on a normal run.

**Out of scope**
- How many threads run, or the load they apply.
- A Performance/Efficiency breakdown.

**Success criteria**
- The banner's core count equals `sysctl -n hw.ncpu`.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `cpu_sing.c`: `main` → `show_banner` argument | system | to change |
| `tests/smoke.sh`: new gate | proof | to add |

## 5. Functional Domain Changes
**Current state:** Ensemble = number of workers (`ncpu − 1` with the GPU).

**Target state:** Ensemble = workers + conductor (`ncpu` with or without the GPU).

**Rules:** the banner counts cores the program keeps busy, not threads of one kind.

## 6. Critical Path
1. Pass workers + conductor to `show_banner` → 2. smoke gate → 3. smoke test passes.

**Completion condition:** `tests/smoke.sh` passes, including the new gate.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Integration | Banner shows "`<hw.ncpu>` CPU cores" | `tests/smoke.sh` | delivery |
| G2 | Integration | Existing gates still pass | `tests/smoke.sh` | delivery |

## 8. Expected Outcome
On the M1 Pro the banner reads "Ensemble   10 CPU cores + Apple M1 Pro GPU".

## 9. Additional Information
`sysctlbyname("hw.ncpu")` falls back to 8 if the call fails; its return value is not checked. That is
acceptable: 8 is a safe guess for any Apple Silicon Mac, and the number only sets how many threads run.
