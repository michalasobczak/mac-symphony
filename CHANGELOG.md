# Changelog

What has actually been delivered, by date (newest first). Intent of changes: [specs/](specs/README.md).
Proof: [tests/smoke.sh](tests/smoke.sh).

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
