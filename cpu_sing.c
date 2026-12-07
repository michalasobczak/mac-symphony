// cpu_sing.c — Mac gra "Odę do radości" piskiem zasilacza (Apple Silicon).
//
// Rdzenie CPU i GPU przełączają się w rytmie nuty między pełnym obciążeniem
// a uśpieniem (WFE). Skoki poboru prądu słychać jako ton z ładowarki/VRM.
// Najgłośniej przy podłączonej ładowarce — ucho przy klawiaturze.
//
// Kompilacja:
//   clang -O2 -fobjc-arc -o cpu_sing cpu_sing.c gpu.m -framework Metal -framework Foundation
// Uruchomienie:
//   ./cpu_sing        (Ctrl+C przerywa)

#include <arm_neon.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/qos.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include "gpu.h"

#define OCTAVE 3      // ~2-3 kHz — najgłośniej na M1 Pro + ładowarka
#define DUTY   0.5

static _Atomic double g_freq = 0.0;   // 0 = cisza
static _Atomic int g_run = 1;
static double g_ticks_per_sec;
static uint64_t g_t0;
static volatile float g_sink;

static double now_sec(void) {
    return (double)(mach_absolute_time() - g_t0) / g_ticks_per_sec;
}

// Faza nuty liczona od wspólnego zegara => wszystkie rdzenie i GPU w takt
static int gate_now(void) {
    double f = atomic_load_explicit(&g_freq, memory_order_relaxed);
    if (f <= 0.0) return 0;
    double ph = now_sec() * f;
    return ph - floor(ph) < DUTY;
}

static void *cpu_worker(void *arg) {
    (void)arg;
    float32x4_t a[8];
    for (int i = 0; i < 8; i++) a[i] = vdupq_n_f32((float)i * 0.001f);
    const float32x4_t m = vdupq_n_f32(0.999999f), c = vdupq_n_f32(1e-7f);

    while (atomic_load_explicit(&g_run, memory_order_relaxed)) {
        if (atomic_load_explicit(&g_freq, memory_order_relaxed) <= 0.0) {
            usleep(500);                       // pauza między nutami
        } else if (gate_now()) {
            for (int i = 0; i < 64; i++)       // ~150 ns pełnego obciążenia SIMD
                for (int k = 0; k < 8; k++) a[k] = vfmaq_f32(a[k], m, c);
        } else {
            __asm__ volatile("wfe");           // rdzeń śpi => duży skok prądu
        }
    }
    float s = 0;
    for (int i = 0; i < 8; i++) s += vaddvq_f32(a[i]);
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

// ── wygląd w terminalu ───────────────────────────────────────────────────────
static int g_tty;                                   // kolory tylko w terminalu
#define K(code) (g_tty ? (code) : "")
#define RESET   K("\033[0m")
#define DIM     K("\033[2m")
#define BOLD    K("\033[1m")

static void fg(int c) { if (g_tty) printf("\033[38;5;%dm", c); }

static const char *note_name(int semis_from_a4, char *buf) {
    static const char *N[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    int k = semis_from_a4 + 9;                      // od C4
    int idx = ((k % 12) + 12) % 12;
    int oct = 4 + (int)floor(k / 12.0);
    sprintf(buf, "%s%d", N[idx], oct);
    return buf;
}

static void show_banner(int ncpu, const char *gpu, int lo, int hi) {
    // magenta → fiolet → błękit → cyjan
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
    if (g_tty) printf("\033[?25l");                 // schowaj kursor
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
        if (k < done) fg(57 + (k * 30 / W));        // gradient na pasku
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

int main(void) {
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    g_ticks_per_sec = 1e9 * (double)tb.denom / (double)tb.numer;
    g_t0 = mach_absolute_time();
    signal(SIGINT, on_sigint);

    int ncpu = 8;
    size_t sz = sizeof(ncpu);
    sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);

    int use_gpu = gpu_start() == 0;
    int nworkers = use_gpu ? ncpu - 1 : ncpu;   // jeden rdzeń dyryguje GPU
    pthread_t th[256], gpu_th;
    if (nworkers > 256) nworkers = 256;
    for (int i = 0; i < nworkers; i++) th[i] = spawn(cpu_worker);
    if (use_gpu) gpu_th = spawn(gpu_conductor);

    // "Oda do radości" (Beethoven, domena publiczna). Półtony od A4 (440 Hz).
    enum { C = -9, D = -7, E = -5, F = -4, G = -2 };
    const int notes[] = { E,E,F,G, G,F,E,D, C,C,D,E, E,D,D,
                          E,E,F,G, G,F,E,D, C,C,D,E, D,C,C };
    const double len[] = { 1,1,1,1, 1,1,1,1, 1,1,1,1, 1.5,0.5,2,
                           1,1,1,1, 1,1,1,1, 1,1,1,1, 1.5,0.5,2 };
    const double beat = 0.4;
    const size_t total = sizeof(notes) / sizeof(notes[0]);

    g_tty = isatty(STDOUT_FILENO);
    show_banner(nworkers, use_gpu ? gpu_name() : NULL, C + 12 * OCTAVE, G + 12 * OCTAVE);

    size_t i = 0;
    for (; i < total && atomic_load(&g_run); i++) {
        int s = notes[i] + 12 * OCTAVE;
        show_note(s, i, total);
        play(440.0 * pow(2.0, s / 12.0), len[i] * beat * 0.85);
        play(0, len[i] * beat * 0.15);         // krótka cisza = artykulacja
    }

    atomic_store(&g_run, 0);
    for (int i = 0; i < nworkers; i++) pthread_join(th[i], NULL);
    if (use_gpu) {
        pthread_join(gpu_th, NULL);
        gpu_stop();
    }
    if (g_tty) printf("\033[?25h");                 // przywróć kursor
    printf("\n\n");
    fg(219);
    if (i < total) printf("%s   ✦  Intermission — the orchestra has left the stage.  ✦%s\n\n", BOLD, RESET);
    else           printf("%s   ✦  Fin. Thank you for listening!  ✦%s\n\n", BOLD, RESET);
    return 0;
}
