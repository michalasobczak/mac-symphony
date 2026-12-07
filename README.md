# Mac Symphony

Mac na Apple Silicon gra „Odę do radości” piskiem własnego zasilania.

Rdzenie CPU i GPU (Metal) jednocześnie przełączają się w rytmie nuty między pełnym
obciążeniem a uśpieniem (`wfe`). Skoki poboru prądu wprawiają w drgania cewki
w ładowarce i sekcji zasilania — słychać melodię (coil whine).

Testowane na MacBooku Pro M1 Pro, najgłośniej w zakresie ~2–3 kHz.

## Uruchomienie

```bash
clang -O2 -fobjc-arc -o cpu_sing cpu_sing.c gpu.m -framework Metal -framework Foundation
./cpu_sing
```

Podłącz ładowarkę i przyłóż ucho do kostki zasilacza. Ctrl+C przerywa.
