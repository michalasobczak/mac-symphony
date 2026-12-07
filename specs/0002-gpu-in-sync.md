# 0002 — GPU pulses in sync with the CPU

Status: delivered · Depends on: 0001 · Unblocks: 0003

## 1. TL;DR
A Metal compute kernel on the GPU reads a gate flag in unified memory and runs FMA at full power while
the gate is open. A conductor thread on the CPU flips the gate on the same shared clock as the CPU
workers. macOS's interactivity watchdog limits how long a kernel may run; 250 µs slices and 5 ms
command buffers keep it almost always quiet.

## 2. Abstract
The owner asked to add the GPU "so it will be really loud". On Apple Silicon the CPU and GPU share
one chip and its power delivery, so pulsing both should increase the current swing.

A GPU cannot start and stop thousands of times a second through command-buffer submission (too much
latency). Instead, a kernel stays resident and polls a flag that the CPU writes into shared memory.

The first version ran 40 ms kernels. macOS killed them with `kIOGPUCommandBufferCallbackErrorImpactingInteractivity`,
because they blocked screen drawing. Short-lived threads (each lives at most `SLICE_US` = 250 µs) let
the GPU scheduler fit other work in between.

## 3. Objective
**Goals**
- GPU load gated by the same note phase as the CPU workers.
- No visible effect on the desktop and only rare dropped batches.

**Out of scope**
- An offline-compiled `.metallib` (the shader is compiled from source at start-up).

**Success criteria**
- The GPU is busy for most of the playing time.
- Fewer than 1% of command buffers are dropped.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `gpu.m`: Metal device, kernel source, feeder thread | system | exists |
| `gpu.h`: `gpu_start`, `gpu_update`, `gpu_stop`, `gpu_name` | system | exists |
| `cpu_sing.c`: `gpu_conductor` thread | system | exists |

## 5. Functional Domain Changes
**Current state:** only the CPU pulses (0001).

**Target state:**
- Shared buffer `Ctl { gate, tick }`, where `tick` is in µs since start.
- The conductor thread writes `gate` and `tick` continuously.
- The feeder thread keeps up to 3 command buffers in flight. Each covers a 5 ms window (`end_tick`)
  and dispatches 256 × 8192 threads.
- A kernel thread loops until `tick ≥ min(start + 250 µs, end_tick)`. While `gate` is open it runs
  64 × 4 `fma` per iteration.
- On stop, `tick` is set to `0xFFFFFFFF` so every kernel exits, and the queue is drained.

**Rules:**
- When the GPU is in use, one CPU core is given up for the conductor.
- Dropped batches are ignored, since a missed 5 ms window is only a tiny gap in the tone.

## 6. Critical Path
1. Kernel and feeder → 2. conductor thread → 3. handle the interactivity watchdog → 4. measure
busy time and drops → 5. remove the diagnostics.

**Completion condition:** a full melody runs with the GPU busy for most of the time.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Integration | `gpu_start` succeeds and the banner names the GPU | `tests/smoke.sh` | 0003 |
| G2 | Integration | Busy ≥ 85% of play time, drops < 1% | temporary counters (2026-12-07): 3 s tone 2.58 s busy, 1/278 dropped; melody 10.85 s busy, 2/1128 dropped | — |
| G3 | Manual | Loudness with GPU vs. without | owner: "no change" | — |

## 8. Expected Outcome
The banner reads "9 CPU cores + Apple M1 Pro GPU". CPU and GPU pulse together while the desktop stays
responsive.

## 9. Additional Information
**Finding:** on the owner's M1 Pro, adding the GPU did not make the tone audibly louder (G3). The
bigger jump came from deep CPU idle (`wfe`, 0001). The GPU stays in because it costs nothing audible
and widens the current swing on paper.

**Technical debt:**
- Coherence between CPU writes and GPU atomic reads during a running kernel works on Apple Silicon
  in practice, but Metal does not formally guarantee it.
- The run-time counters used for G2 were removed, so G2 cannot be re-run without adding them back.
