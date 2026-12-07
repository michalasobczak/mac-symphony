# 0004 — Octave option `-o`

Status: delivered · Depends on: 0001, 0003 · Unblocks: —

## 1. TL;DR
`./cpu_sing -o N` transposes the melody by N octaves (0–5, default 3), so each machine can be tuned to
the range where its power rails whine loudest. Invalid values are rejected with a usage message, and
the banner's range line follows the chosen octave.

## 2. Abstract
The listening tests in 0001 used `-o` to find the loudest range on the owner's M1 Pro (octave 3). When
the experiment modes were removed, all command-line options went with them, and `OCTAVE` became a
compile-time constant (technical debt in 0001). The owner then tried other octaves, and "octaves do
nothing": the program silently ignored every argument.

Loudness depends heavily on the individual machine, so the octave has to be adjustable without
recompiling. Only `-o` comes back. Duty, thread count and the `tone`/`sweep` modes stay out until a
spec needs them (manifesto §5).

## 3. Objective
**Goals**
- `-o N` with N an integer from 0 to 5, default 3.
- `-h` prints usage. Any unknown option, extra argument or invalid N prints usage to stderr and
  exits with code 2, without playing.

**Out of scope**
- Duty, thread count, tone/sweep modes, other melodies.

**Success criteria**
- `-o 2` plays one octave lower than the default (first note E6, 1318.5 Hz).
- Bad input never starts the orchestra.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `cpu_sing.c`: argument parsing, `octave` variable replacing `OCTAVE` | system | to change |
| `tests/smoke.sh`: gates for `-o` | system | to change |
| `README.md`: usage, octave table, spec list | docs | to change |

## 5. Functional Domain Changes
**Current state:** `main(void)`; octave fixed at 3; arguments ignored.

**Target state:**
| `-o` | Range | Frequencies |
|---|---|---|
| 0 | C4–G4 | 262–392 Hz |
| 1 | C5–G5 | 523–784 Hz |
| 2 | C6–G6 | 1047–1568 Hz |
| 3 (default) | C7–G7 | 2093–3136 Hz |
| 4 | C8–G8 | 4186–6272 Hz |
| 5 | C9–G9 | 8372–12544 Hz |

**Rules:**
- N is parsed strictly (whole string, base 10).
- Arguments are validated before any thread starts or the GPU is touched.

## 6. Critical Path
1. Parse arguments → 2. replace the constant with a variable → 3. smoke-test gates → 4. docs.

**Completion condition:** the smoke test passes with the new gates, and `-o 2` audibly plays lower.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Integration | `-o 2` → first note line `E6 1318.5 Hz`, range `C6 – G6` | `tests/smoke.sh` | — |
| G2 | Integration | `-o 9`, `-o x` and an extra argument → exit code 2, usage on stderr, no banner | `tests/smoke.sh` | — |
| G3 | Integration | `-h` → usage, exit code 0 | `tests/smoke.sh` | — |
| G4 | Manual | Different `-o` values sound at different pitches | owner listening test | — |

## 8. Expected Outcome
`./cpu_sing -o 2` plays an octave lower, `./cpu_sing -o 4` an octave higher, and `./cpu_sing` alone
behaves as before.

## 9. Additional Information
Resolves the "`OCTAVE` is a compile-time constant" technical debt from 0001.

**Lesson:** removing the experiment modes also removed a knob the owner still needed, and nothing
reported the ignored arguments. From now on, unknown arguments are rejected instead of ignored.
