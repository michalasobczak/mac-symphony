# 0003 — Terminal stage: ASCII banner and live notes

Status: delivered · Depends on: 0001, 0002 · Unblocks: —

## 1. TL;DR
The program opens with a big MAC SYMPHONY banner in block letters with a color gradient, a concert
"programme" and a live now-playing line (note, frequency, progress bar). All text is in English, and
the project is framed as "a chip orchestra for Apple Silicon".

## 2. Abstract
The first output was a single Polish line. The owner asked for "an out-of-this-world ASCII art, but in
English".

The tagline began as "a power-supply orchestra". The owner pointed out it is a chip orchestra: the
chip plays the rhythm, and the power rails are only the loudspeaker. The venue line now names the
power rails under the keyboard, which is also where the owner hears it best.

## 3. Objective
**Goals**
- Block-letter banner (MAC above SYMPHONY), at most 80 columns wide.
- Programme lines: ensemble (cores + GPU name), program, range, venue, listening hint.
- Live line updated in place for every note; ending message for a full run and for Ctrl+C.

**Out of scope**
- A full-screen TUI and any dependency beyond libc.

**Success criteria**
- Readable with and without color.
- No ANSI codes when stdout is not a terminal.

## 4. Artefact Inventory
| Artefact | Kind | Status |
|---|---|---|
| `cpu_sing.c`: `BANNER`, `show_banner`, `show_note`, `note_name` | system | exists |
| `gpu.m`: `gpu_name` | system | exists |

## 5. Functional Domain Changes
**Current state:** `Gram: N rdzeni CPU + GPU. Ucho przy ładowarce :)`

**Target state:**
- 256-color gradient magenta → violet → blue → cyan, one color per banner row.
- The live line shows `♫ E7 2637.0 Hz ▕████░░░▏ 12/30`.
- The cursor is hidden while playing and restored at the end.
- Ending messages: "Fin. Thank you for listening!" after a full run, "Intermission — the orchestra
  has left the stage." after Ctrl+C.

**Rules:**
- Color only when `isatty(STDOUT_FILENO)`.
- Banner width 79 columns.

## 6. Critical Path
1. Generate the block letters → 2. banner and programme → 3. live note line → 4. English UI and
"chip orchestra" wording.

**Completion condition:** the owner sees the banner in their terminal during a full run.

## 7. Control Gates
| # | Type | Pass condition | Verification | Blocks |
|---|---|---|---|---|
| G1 | Integration | Output contains `A chip orchestra for Apple Silicon`, the first note line and `Intermission` after SIGINT | `tests/smoke.sh` | — |
| G2 | Integration | No escape sequences when piped | `tests/smoke.sh` | — |
| G3 | Manual | Banner looks right in the owner's terminal | full run in the Terminal panel, 2026-12-07 | — |

## 8. Expected Outcome
Running `./cpu_sing` feels like a small concert: banner, programme, live notes and a closing bow.

## 9. Additional Information
The range line is computed from the lowest and highest notes, so it stays correct if `OCTAVE` changes.
