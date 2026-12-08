// cpu_sing.c — Mac Symphony: a chip orchestra for Apple Silicon.
//
// CPU cores and the GPU switch between full load and sleep (WFE) in the rhythm
// of each note. The current pulses make the power rails under the keyboard
// whine at the pitch of the note. Loudest with the charger plugged in.
//
// Build:
//   clang -O2 -fobjc-arc -o cpu_sing cpu_sing.c gpu.m -framework Metal -framework Foundation
// Run:
//   ./cpu_sing [-o N]   N = octave 0–5, default 3 (Ctrl+C stops)

#include <arm_neon.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/qos.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include "gpu.h"

#define OCTAVE_DEFAULT 3   // C7–G7, ~2–3 kHz: loudest on the tested M1 Pro (spec 0004)
#define OCTAVE_MIN     0
#define OCTAVE_MAX     5
#define DUTY           0.5

static _Atomic double g_freq = 0.0;   // 0 = silence
static _Atomic int g_run = 1;
static double g_ticks_per_sec;
static uint64_t g_t0;
static volatile float g_sink;

static double now_sec(void) {
    return (double)(mach_absolute_time() - g_t0) / g_ticks_per_sec;
}

// Note phase from one shared clock => every core and the GPU stay in step
static int gate_now(void) {
    double f = atomic_load_explicit(&g_freq, memory_order_relaxed);
    if (f <= 0.0) return 0;
    double ph = now_sec() * f;
    return ph - floor(ph) < DUTY;
}

static void *cpu_worker(void *arg) {
    (void)arg;
    // 16 independent chains = 4 FMA pipes × 4-cycle latency: all pipes busy (spec 0005)
    float32x4_t a[16];
    for (int i = 0; i < 16; i++) a[i] = vdupq_n_f32((float)i * 0.001f);
    const float32x4_t m = vdupq_n_f32(0.999999f), c = vdupq_n_f32(1e-7f);

    while (atomic_load_explicit(&g_run, memory_order_relaxed)) {
        if (atomic_load_explicit(&g_freq, memory_order_relaxed) <= 0.0) {
            usleep(500);                       // rest between notes
        } else if (gate_now()) {
            for (int i = 0; i < 32; i++)       // 512 FMAs, ~40 ns of full SIMD load
                for (int k = 0; k < 16; k++) a[k] = vfmaq_f32(a[k], m, c);
        } else {
            __asm__ volatile("wfe");           // core sleeps => big drop in current
        }
    }
    float s = 0;
    for (int i = 0; i < 16; i++) s += vaddvq_f32(a[i]);
    g_sink = s;
    return NULL;
}

static void *gpu_conductor(void *arg) {
    (void)arg;
    while (atomic_load_explicit(&g_run, memory_order_relaxed)) {
        gpu_update(gate_now(), (uint32_t)(now_sec() * 1e6));
        for (int i = 0; i < 8; i++) __asm__ volatile("isb");
    }
    return NULL;
}

static void on_sigint(int sig) { (void)sig; atomic_store(&g_run, 0); }

static void play(double hz, double sec) {
    atomic_store(&g_freq, hz);
    double end = now_sec() + sec;
    while (atomic_load(&g_run) && now_sec() < end) usleep(2000);
}

static const char *BANNER[] = {
    "                         ███╗   ███╗  █████╗   ██████╗",
    "                         ████╗ ████║ ██╔══██╗ ██╔════╝",
    "                         ██╔████╔██║ ███████║ ██║     ",
    "                         ██║╚██╔╝██║ ██╔══██║ ██║     ",
    "                         ██║ ╚═╝ ██║ ██║  ██║ ╚██████╗",
    "                         ╚═╝     ╚═╝ ╚═╝  ╚═╝  ╚═════╝",
    "",
    "███████╗ ██╗   ██╗ ███╗   ███╗ ██████╗  ██╗  ██╗  ██████╗  ███╗   ██╗ ██╗   ██╗",
    "██╔════╝ ╚██╗ ██╔╝ ████╗ ████║ ██╔══██╗ ██║  ██║ ██╔═══██╗ ████╗  ██║ ╚██╗ ██╔╝",
    "███████╗  ╚████╔╝  ██╔████╔██║ ██████╔╝ ███████║ ██║   ██║ ██╔██╗ ██║  ╚████╔╝ ",
    "╚════██║   ╚██╔╝   ██║╚██╔╝██║ ██╔═══╝  ██╔══██║ ██║   ██║ ██║╚██╗██║   ╚██╔╝  ",
    "███████║    ██║    ██║ ╚═╝ ██║ ██║      ██║  ██║ ╚██████╔╝ ██║ ╚████║    ██║   ",
    "╚══════╝    ╚═╝    ╚═╝     ╚═╝ ╚═╝      ╚═╝  ╚═╝  ╚═════╝  ╚═╝  ╚═══╝    ╚═╝   ",
};

// ── terminal UI ──────────────────────────────────────────────────────────────
static int g_tty;                                   // colors only on a terminal
#define K(code) (g_tty ? (code) : "")
#define RESET   K("\033[0m")
#define DIM     K("\033[2m")
#define BOLD    K("\033[1m")

static void fg(int c) { if (g_tty) printf("\033[38;5;%dm", c); }

static const char *note_name(int semis_from_a4, char *buf) {
    static const char *N[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    int k = semis_from_a4 + 9;                      // relative to C4
    int idx = ((k % 12) + 12) % 12;
    int oct = 4 + (int)floor(k / 12.0);
    sprintf(buf, "%s%d", N[idx], oct);
    return buf;
}

static void show_banner(int ncpu, const char *gpu, int lo, int hi) {
    // magenta → violet → blue → cyan
    static const int grad[] = { 199,200,201,165,129,93, 0, 57,63,69,75,81,87 };
    char a[8], b[8];
    printf("\n");
    fg(240); printf("     ♪          ♫              ♩            ♬             ♪          ♫\n\n");
    for (size_t r = 0; r < sizeof(BANNER) / sizeof(BANNER[0]); r++) {
        fg(grad[r]);
        printf("%s%s%s\n", BOLD, BANNER[r], RESET);
    }
    printf("\n");
    fg(244); printf("  ─────────────────────────────────────────────────────────────────────────────\n");
    fg(219); printf("%s               ♫  A chip orchestra for Apple Silicon  ♫%s\n", BOLD, RESET);
    fg(244); printf("  ─────────────────────────────────────────────────────────────────────────────%s\n\n", RESET);
    printf("   %sEnsemble%s   %d CPU cores%s%s\n", DIM, RESET, ncpu, gpu ? " + " : "", gpu ? gpu : "");
    printf("   %sProgram %s   Ode to Joy  ·  Ludwig van Beethoven, 1824\n", DIM, RESET);
    printf("   %sRange   %s   %s – %s  (%.0f – %.0f Hz)\n", DIM, RESET,
           note_name(lo, a), note_name(hi, b),
           440.0 * pow(2.0, lo / 12.0), 440.0 * pow(2.0, hi / 12.0));
    printf("   %sVenue   %s   the power rails under your keyboard, live tonight\n\n", DIM, RESET);
    fg(214); printf("%s   ▶  Put your ear to the keyboard.%s   %sCtrl+C to stop.%s\n\n",
                    BOLD, RESET, DIM, RESET);
    if (g_tty) printf("\033[?25l");                 // hide cursor
    fflush(stdout);
}

static void show_note(int semis, size_t i, size_t total) {
    static const int pal[] = { 201,165,129,93,57,63,69,75,81,87,51 };
    char nb[8];
    const int W = 34;
    int done = (int)((i + 1) * W / total);
    printf("\r   ");
    fg(pal[i % (sizeof(pal) / sizeof(pal[0]))]);
    printf("%s♫  %-4s%s %7.1f Hz   ", BOLD, note_name(semis, nb), RESET,
           440.0 * pow(2.0, semis / 12.0));
    fg(244); printf("▕");
    for (int k = 0; k < W; k++) {
        if (k < done) fg(57 + (k * 30 / W));        // gradient along the bar
        else fg(238);
        printf(k < done ? "█" : "░");
    }
    fg(244); printf("▏%s  %2zu/%zu ", RESET, i + 1, total);
    fflush(stdout);
}

static pthread_t spawn(void *(*fn)(void *)) {
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_set_qos_class_np(&at, QOS_CLASS_USER_INTERACTIVE, 0);
    pthread_create(&t, &at, fn, NULL);
    pthread_attr_destroy(&at);
    return t;
}

static void usage(FILE *to, const char *prog) {
    fprintf(to,
        "usage: %s [-o N]\n"
        "  -o N   octave shift %d–%d (default %d)\n"
        "         0 = C4–G4  262–392 Hz      3 = C7–G7  2093–3136 Hz\n"
        "         1 = C5–G5  523–784 Hz      4 = C8–G8  4186–6272 Hz\n"
        "         2 = C6–G6  1047–1568 Hz    5 = C9–G9  8372–12544 Hz\n"
        "  -h     show this help\n",
        prog, OCTAVE_MIN, OCTAVE_MAX, OCTAVE_DEFAULT);
}

int main(int argc, char **argv) {
    // Validate arguments before any thread starts or the GPU is touched (spec 0004)
    int octave = OCTAVE_DEFAULT, opt;
    while ((opt = getopt(argc, argv, "o:h")) != -1) {
        if (opt == 'h') { usage(stdout, argv[0]); return 0; }
        if (opt == 'o') {
            char *end;
            long v = strtol(optarg, &end, 10);
            if (*optarg && !*end && v >= OCTAVE_MIN && v <= OCTAVE_MAX) { octave = (int)v; continue; }
            fprintf(stderr, "%s: invalid octave '%s'\n", argv[0], optarg);
        }
        usage(stderr, argv[0]);
        return 2;
    }
    if (optind < argc) {
        fprintf(stderr, "%s: unexpected argument '%s'\n", argv[0], argv[optind]);
        usage(stderr, argv[0]);
        return 2;
    }

    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    g_ticks_per_sec = 1e9 * (double)tb.denom / (double)tb.numer;
    g_t0 = mach_absolute_time();
    signal(SIGINT, on_sigint);

    int ncpu = 8;
    size_t sz = sizeof(ncpu);
    sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);

    int use_gpu = gpu_start() == 0;
    int nworkers = use_gpu ? ncpu - 1 : ncpu;   // one core conducts the GPU
    pthread_t th[256], gpu_th;
    if (nworkers > 256) nworkers = 256;
    for (int i = 0; i < nworkers; i++) th[i] = spawn(cpu_worker);
    if (use_gpu) gpu_th = spawn(gpu_conductor);

    // Ode to Joy, Symphony No. 9, Op. 125 (Beethoven, public domain). Semitones from A4 (440 Hz).
    enum { C = -9, D = -7, E = -5, F = -4, G = -2 };
    const int notes[] = { E,E,F,G, G,F,E,D, C,C,D,E, E,D,D,
                          E,E,F,G, G,F,E,D, C,C,D,E, D,C,C };
    const double len[] = { 1,1,1,1, 1,1,1,1, 1,1,1,1, 1.5,0.5,2,
                           1,1,1,1, 1,1,1,1, 1,1,1,1, 1.5,0.5,2 };
    const double beat = 0.4;
    const size_t total = sizeof(notes) / sizeof(notes[0]);

    g_tty = isatty(STDOUT_FILENO);
    // The banner counts every busy core: the workers plus the GPU conductor.
    show_banner(nworkers + use_gpu, use_gpu ? gpu_name() : NULL, C + 12 * octave, G + 12 * octave);

    size_t i = 0;
    for (; i < total && atomic_load(&g_run); i++) {
        int s = notes[i] + 12 * octave;
        show_note(s, i, total);
        play(440.0 * pow(2.0, s / 12.0), len[i] * beat * 0.85);
        play(0, len[i] * beat * 0.15);         // short gap = articulation
    }

    atomic_store(&g_run, 0);
    for (int i = 0; i < nworkers; i++) pthread_join(th[i], NULL);
    if (use_gpu) {
        pthread_join(gpu_th, NULL);
        gpu_stop();
    }
    if (g_tty) printf("\033[?25h");                 // restore cursor
    printf("\n\n");
    fg(219);
    if (i < total) printf("%s   ✦  Intermission — the orchestra has left the stage.  ✦%s\n\n", BOLD, RESET);
    else           printf("%s   ✦  Fin. Thank you for listening!  ✦%s\n\n", BOLD, RESET);
    return 0;
}
