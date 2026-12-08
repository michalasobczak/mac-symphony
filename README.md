```
     ♪          ♫              ♩            ♬             ♪          ♫

                         ███╗   ███╗  █████╗   ██████╗
                         ████╗ ████║ ██╔══██╗ ██╔════╝
                         ██╔████╔██║ ███████║ ██║
                         ██║╚██╔╝██║ ██╔══██║ ██║
                         ██║ ╚═╝ ██║ ██║  ██║ ╚██████╗
                         ╚═╝     ╚═╝ ╚═╝  ╚═╝  ╚═════╝

███████╗ ██╗   ██╗ ███╗   ███╗ ██████╗  ██╗  ██╗  ██████╗  ███╗   ██╗ ██╗   ██╗
██╔════╝ ╚██╗ ██╔╝ ████╗ ████║ ██╔══██╗ ██║  ██║ ██╔═══██╗ ████╗  ██║ ╚██╗ ██╔╝
███████╗  ╚████╔╝  ██╔████╔██║ ██████╔╝ ███████║ ██║   ██║ ██╔██╗ ██║  ╚████╔╝
╚════██║   ╚██╔╝   ██║╚██╔╝██║ ██╔═══╝  ██╔══██║ ██║   ██║ ██║╚██╗██║   ╚██╔╝
███████║    ██║    ██║ ╚═╝ ██║ ██║      ██║  ██║ ╚██████╔╝ ██║ ╚████║    ██║
╚══════╝    ╚═╝    ╚═╝     ╚═╝ ╚═╝      ╚═╝  ╚═╝  ╚═════╝  ╚═╝  ╚═══╝    ╚═╝

  ─────────────────────────────────────────────────────────────────────────────
               ♫  A chip orchestra for Apple Silicon  ♫
  ─────────────────────────────────────────────────────────────────────────────
```

Your Mac plays Beethoven's *Ode to Joy* with no speakers at all. The only sound comes from the power
circuitry under the keyboard.

## Status

**Working.** Tested on a MacBook Pro with the M1 Pro chip. The melody is audible with an ear to the
keyboard, with the charger plugged in. Specs [0001–0006](specs/README.md) are delivered and
[`tests/smoke.sh`](tests/smoke.sh) passes 14/14.

## Getting started

Requires macOS on Apple Silicon and the Xcode Command Line Tools.

```bash
clang -O2 -fobjc-arc -o cpu_sing cpu_sing.c gpu.m -framework Metal -framework Foundation
```
```bash
./cpu_sing
```

Plug in the charger and **put your ear to the keyboard**. Press Ctrl+C to stop.

Every machine whines loudest in a different range. Shift the melody with `-o` (spec
[0004](specs/0004-octave-option.md)):

```bash
./cpu_sing -o 2
```

| `-o` | Range | Frequencies |
|---|---|---|
| 0 | C4–G4 | 262–392 Hz |
| 1 | C5–G5 | 523–784 Hz |
| 2 | C6–G6 | 1047–1568 Hz |
| 3 (default) | C7–G7 | 2093–3136 Hz |
| 4 | C8–G8 | 4186–6272 Hz |
| 5 | C9–G9 | 8372–12544 Hz |

`./cpu_sing -h` shows the help. An invalid value is rejected with exit code 2.

Run the proof (it builds, plays for ~1.5 s, then checks the output):
```bash
./tests/smoke.sh
```

## How it works

The program never touches voltages, clocks or hardware registers. It is an ordinary user process that
controls one thing: **when the cores work and when they sleep.**

1. **Rhythm.** Every CPU core and the GPU follow one shared clock. In the first half of each period of
   the note they run full-throttle SIMD math. In the second half they sleep (`wfe` on the CPU).
2. **Current.** The chip's power draw jumps between high and low at the note's frequency, for example
   2637 times a second for E7.
3. **Power delivery.** The voltage regulators on the logic board follow those pulses, so their
   inductors and capacitors carry current pulses at the same frequency.
4. **Sound.** Inductors flex in the magnetic field (magnetostriction) and ceramic capacitors flex with
   voltage (the piezoelectric effect). They vibrate at the pitch of the note. This is "coil whine".

The chip plays the rhythm, and the power rails are the loudspeaker.

## Domain glossary

| Term | Meaning |
|---|---|
| **Gate** | Whether the current moment is in the loud (load) half of the note's period |
| **Octave** | Shift of the melody in octaves, `-o` 0–5; 3 = C7–G7 by default |
| **Duty** | Fraction of the period spent under load; fixed at 0.5 |
| **Worker** | A CPU thread that runs NEON FMA on 16 independent chains (all 4 FMA pipes busy) while the gate is open and `wfe` while it is closed |
| **Conductor** | The CPU thread that copies the gate and a µs clock into memory shared with the GPU |
| **Slice** | The longest a GPU thread lives (250 µs) before yielding, so macOS can draw the screen |
| **Window** | The span one GPU command buffer covers (5 ms); up to 3 are queued ahead |
| **Coil whine** | Audible vibration of power-delivery inductors and capacitors under pulsed current |

## Functional architecture

```
             mach_absolute_time()  ── one shared clock ──┐
                     │                                    │
   ┌─────────────────┴───────────────┐        ┌───────────┴───────────┐
   │ 9 CPU workers (cpu_sing.c)      │        │ conductor thread      │
   │ gate open  → NEON FMA × 16      │        │ writes gate + tick µs │
   │ gate closed → wfe (sleep)       │        └───────────┬───────────┘
   └─────────────────┬───────────────┘                    │ unified memory
                     │                        ┌───────────┴───────────┐
                     │                        │ GPU kernel (gpu.m)    │
                     │                        │ gate open → fma       │
                     │                        │ 250 µs slices         │
                     │                        └───────────┬───────────┘
                     └──────────── current pulses ────────┘
                                       │
                         power rails under the keyboard  →  ♪
```

- **`cpu_sing.c`:** the melody, CPU workers, GPU conductor and terminal UI (banner, live note line).
- **`gpu.m` / `gpu.h`:** the Metal device, the kernel (compiled from source at start-up) and the
  feeder thread that queues command buffers.

## Critical path

Start → parse and validate `-o` → read `hw.ncpu` → `gpu_start()` → spawn workers and the conductor → banner → for each of the 30
notes: set the frequency, show the note, hold, then rest → stop workers → drain the GPU queue →
restore the cursor → "Fin." (or "Intermission" after Ctrl+C).

## The program

*Ode to Joy* is the main theme of the finale of **Symphony No. 9 in D minor, Op. 125** by Ludwig van
Beethoven (1824, public domain). Mac Symphony plays the first two phrases of the theme, transposed to
C7–G7 (2093–3136 Hz) by default. That range was the loudest in the listening tests (see
[0001](specs/0001-cpu-coil-whine-melody.md)).

## Tips

- **Hardware.** How loud it is depends a lot on the individual machine: some are clearly audible,
  others barely.
- **Charger.** Keep the charger plugged in with the battery not charging (for example held at 80%).
- **Quiet first.** Start with the Mac cool. If the fans spin up, their noise drowns out the orchestra.
- **macOS and the GPU.** macOS sometimes drops a GPU batch to keep the screen responsive. This can
  cause tiny gaps in the tone and is harmless.

## Specifications

| # | Specification | Status |
|---|---|---|
| 0001 | [CPU plays a melody through coil whine](specs/0001-cpu-coil-whine-melody.md) | delivered |
| 0002 | [GPU pulses in sync with the CPU](specs/0002-gpu-in-sync.md) | delivered |
| 0003 | [Terminal stage: ASCII banner and live notes](specs/0003-terminal-stage.md) | delivered |
| 0004 | [Octave option `-o`](specs/0004-octave-option.md) | delivered |
| 0005 | [Louder: saturate the FMA units](specs/0005-louder.md) | delivered |
| 0006 | [Banner shows every busy core](specs/0006-banner-core-count.md) | delivered |

## More

- [CHANGELOG.md](CHANGELOG.md): what was delivered and measured, by date.
- [MANIFESTO.md](MANIFESTO.md): implementation principles.
- [specs/](specs/README.md): one specification per change.

**Methodology:** [Rondo](https://workwithrondo.com), CDD (Context-Driven Development). The README holds
the current state, `specs/` the intent of every change, `CHANGELOG.md` what was delivered, and tests
the proof.
