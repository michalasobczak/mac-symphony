# Changelog

What has actually been delivered, by date (newest first). Intent of changes: [specs/](specs/README.md).
Proof: [tests/smoke.sh](tests/smoke.sh).

## 2026-12-08: Banner counts every core

[0006](specs/0006-banner-core-count.md): the core count from `hw.ncpu` was right (10 on the M1 Pro: 8 P +
2 E), but with the GPU in use the banner showed only the 9 workers and left out the conductor thread,
which also keeps a core busy.
- "Ensemble" now shows workers + conductor: "10 CPU cores + Apple M1 Pro GPU".
- New smoke gate compares the banner with `sysctl -n hw.ncpu` (14/14 pass).

## 2026-12-07: Louder

[0005](specs/0005-louder.md): the CPU workers had only 8 independent FMA chains, half of what an M1 Pro
core needs to keep its 4 FMA pipes busy.
- 16 chains: measured 6.10 → 12.63 G vector FMA/s per core (24 chains 11.70, 32 chains 7.56 from
  register spills).
- The GPU kernel now runs 8 independent `float4` chains per thread instead of 4 scalar ones.
- Announced A/B listening test (old A vs new B, A B A B × 5 s): the owner heard **B louder**.

## 2026-12-07: Octave option is back

[0004](specs/0004-octave-option.md): the owner found that "octaves do nothing". When the experiment
modes were removed, `-o` went too, and the program silently ignored every argument.
- `./cpu_sing -o N` transposes the melody by N octaves (0–5, default 3). The banner's range follows.
- `-h` shows help. Invalid values and unexpected arguments exit with code 2 before anything plays.
- `tests/smoke.sh` grew from 7 to 13 gates (all pass).

## 2026-12-07: Rondo methodology adopted

The project now follows [Rondo](https://workwithrondo.com) CDD:
- The README describes the current state and shows the full banner.
- [specs 0001–0003](specs/README.md) were written after the fact for the work below, including the
  listening-test findings.
- New: `CHANGELOG.md`, `MANIFESTO.md`, `AGENTS.md`, and `tests/smoke.sh`, which covers the
  integration gates (7/7 pass).
- Code comments were translated to English.

## 2026-12-07: Terminal stage

[0003](specs/0003-terminal-stage.md):
- The program opens with a MAC SYMPHONY block-letter banner in a magenta→cyan gradient.
- A concert programme follows: ensemble, program, range, venue.
- A live now-playing line shows the note, frequency and progress bar. The closing message is
  "Fin." after a full run and "Intermission" after Ctrl+C.
- All output is in English, tagged "A chip orchestra for Apple Silicon".

## 2026-12-07: GPU joins the orchestra

[0002](specs/0002-gpu-in-sync.md): a Metal kernel polls a gate flag in unified memory, and a CPU
conductor thread flips it on the shared clock.
- The first 40 ms kernels were killed by macOS ("Impacting Interactivity"). Threads now live at most
  250 µs each, inside 5 ms command buffers.
- Measured: the GPU was busy 10.85 s of the melody, with 2 of 1128 batches dropped.
- The owner heard no difference in loudness with the GPU added.

## 2026-12-07: First notes from the chip

[0001](specs/0001-cpu-coil-whine-melody.md): `cpu_sing` modulates the load on every core to play
*Ode to Joy* (Symphony No. 9, Op. 125).
- An `isb` spin as idle was inaudible. Real sleep with `wfe` made the 100–6000 Hz sweep audible.
- The announced 12-step listening test settled on C7–G7 (~2–3 kHz).
- The `tone`/`sweep` experiment modes and command-line options were then removed. Published as
  `michalasobczak/mac-symphony`.
