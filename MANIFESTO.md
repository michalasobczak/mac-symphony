# Engineering Manifesto: Mac Symphony

Implementation rules binding on every specification (`specs/`). A specification may depart from them
only explicitly, in its "Additional Information → Technical debt" section.

## 1. User space only
- The program shapes the sound only by deciding when cores work and when they sleep.
- No `sudo`, kernel extensions, private frameworks, or writes to voltages, clocks or hardware registers.
- If an idea needs privileges, it is out of scope.

## 2. One clock for the whole orchestra
- Every player (CPU worker, GPU kernel) derives the note phase from the same `mach_absolute_time()`
  origin. Pulses must add up, not blur.
- Pitch comes from that clock, never from loop counts or sleep durations.

## 3. The ear is the final judge
- Loudness and pitch are confirmed by a human listening test, recorded in the spec's Control Gates
  with date and machine.
- Every listening experiment is written down as a finding, including the ones that failed (for
  example "`isb` idle was inaudible").

## 4. Be a good guest on the machine
- Play in short pieces. Stop cleanly on Ctrl+C, with the cursor restored and the GPU queue drained.
- Do not starve the desktop. GPU work is sliced so macOS can still draw the screen.
- Rests between notes are real idle (`usleep`), not spinning.

## 5. Small and dependency-free
- C and Objective-C with system frameworks only (Metal, Foundation). One `clang` command builds it.
- The simplest code that satisfies the spec. Options and modes are added only when a spec needs them.

## 6. English in the repository
- Code, comments, documentation, specs and commit messages are written in English.
