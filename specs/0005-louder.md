# 0005 — Louder: saturate the FMA units

Status: delivered · Depends on: 0001, 0002 · Unblocks: —

## 1. TL;DR
The CPU workers kept only 8 independent FMA chains, which is half of what an M1 Pro performance core
needs to keep all its FMA pipes busy. Raising them to 16 doubles the work done in the "loud" half of
each period (measured 6.1 → 12.6 G vector FMA/s per core). That means a bigger current swing. The GPU
kernel gets more independent chains for the same reason. An announced A/B listening test decides
whether this is louder.

## 2. Abstract
The owner asked to play "a bit louder". In user space, loudness can only come from a bigger difference
in current between the load and sleep halves of each period (manifesto §1). The sleep half is already
as deep as user space allows (`wfe`, 0001). The load half was not at full power:
- A Firestorm core has 4 FP/SIMD pipes with 4-cycle FMA latency, so it needs ≥ 16 independent
  accumulators to issue 4 FMA per cycle. With 8 it issues about 2.
- The GPU kernel ran 4 scalar chains per thread.

Options considered:
- **Duty cycle.** For a square wave the fundamental is strongest at 0.5, so it stays.
- **Memory streaming** to add DRAM power. On-package memory sits on separate rails and would stall
  the FMA. Left for later if this is not enough.

## 3. Objective
**Goals**
- CPU: 16 NEON accumulators per worker.
- GPU: 8 independent `float4` chains per thread.

**Out of scope**
- Changing duty, the idle method, or adding memory traffic.

**Success criteria**
- CPU FMA throughput per core about 2× (benchmark).
- The owner hears B (new) as louder than A (old) in a blind, announced A/B test.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `cpu_sing.c`: `cpu_worker` load loop | system | to change |
| `gpu.m`: kernel load loop | system | to change |

## 5. Functional Domain Changes
**Current state:**
- CPU load chunk: 64 × 8 `vfmaq_f32`, about 2 FMA/cycle.
- GPU load chunk: 64 × 4 scalar `fma`.

**Target state:**
- CPU load chunk: 32 × 16 `vfmaq_f32`. The same 512 FMAs, issued about 4 per cycle, so the gate is
  checked about twice as often.
- GPU load chunk: 32 × 8 `float4` `fma`.

**Rules:** the load chunk stays well under one period of the highest note (C9–G9, ≥ 80 µs).

## 6. Critical Path
1. Benchmark chain counts → 2. change CPU and GPU loops → 3. smoke test → 4. A/B listening test →
5. keep the change if B is louder (otherwise revert and record the finding).

**Completion condition:** the A/B verdict is recorded here.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Unit | 16 chains ≥ 1.8× the throughput of 8 chains on one core | benchmark 2026-12-07: 6.10 → 12.63 G vec-FMA/s (2.07×); 24 chains 11.70, 32 chains 7.56 (register spills) | G3 |
| G2 | Integration | Existing smoke gates still pass | `tests/smoke.sh`: 13/13 | G3 |
| G3 | Manual | B is louder than A in an announced A/B test | owner, 2026-12-07, A B A B × 5 s at `-o 3`: **"B louder"** | delivery |

## 8. Expected Outcome
The same melody, played noticeably louder on the same machine.

## 9. Additional Information
**Verdict (2026-12-07, MacBook Pro M1 Pro, charger attached):** the owner heard B as louder. The change
stays.

**Next lever if more is needed:** memory streaming in the load half (see Abstract).

Had B not been louder, the plan was to revert the change and record that, on this machine, the swing
is limited by the power delivery's response rather than by core load.
