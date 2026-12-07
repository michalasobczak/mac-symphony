// gpu.m — GPU (Metal) pulsujący w takt z CPU.
//
// Idea: na GPU ciągle działa kernel, który w pętli czyta wspólną (unified
// memory) flagę "gate". Gdy gate=1, mieli FMA na pełnej mocy; gdy gate=0,
// tylko kręci się w pustej pętli. Flagę przełącza wątek CPU w rytm
// częstotliwości nuty. Kernele są krótkie (okna ~40 ms), żeby nie wpaść
// w watchdog GPU; kolejne są dokładane z wyprzedzeniem, więc nie ma przerw.

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdatomic.h>
#include <stdio.h>
#include "gpu.h"

typedef struct { _Atomic uint32_t gate; _Atomic uint32_t tick; } Ctl;

static NSString *const kSrc = @R"(
#include <metal_stdlib>
#define SLICE_US 250u
using namespace metal;
struct Ctl { atomic_uint gate; atomic_uint tick; };

kernel void sing(device Ctl *ctl          [[buffer(0)]],
                 constant uint &end_tick  [[buffer(1)]],
                 device float *out        [[buffer(2)]],
                 uint id [[thread_position_in_grid]])
{
    float a = float(id) * 1e-6f, b = 0.999999f, c = 1e-7f;
    float d = a + 1.0f, e = a + 2.0f, f = a + 3.0f;
    // Każdy wątek żyje max SLICE_US µs, potem ustępuje miejsca kolejnym grupom —
    // dzięki temu macOS może wcisnąć rysowanie ekranu (inaczej ubija kernel).
    uint start = atomic_load_explicit(&ctl->tick, memory_order_relaxed);
    uint slice_end = min(start + SLICE_US, end_tick);
    for (uint it = 0; it < 2000000u; it++) {       // bezpiecznik
        uint now = atomic_load_explicit(&ctl->tick, memory_order_relaxed);
        if (now >= slice_end) break;
        if (atomic_load_explicit(&ctl->gate, memory_order_relaxed)) {
            for (int k = 0; k < 64; k++) {
                a = fma(a, b, c); d = fma(d, b, c);
                e = fma(e, b, c); f = fma(f, b, c);
            }
        }
    }
    if (a + d + e + f == 12345.0f) out[0] = a;     // żeby kompilator nie wyciął pracy
}
)";

static id<MTLDevice> dev;
static id<MTLCommandQueue> queue;
static id<MTLComputePipelineState> pso;
static id<MTLBuffer> ctlBuf, outBuf;
static Ctl *ctl;
static _Atomic int running;
static dispatch_semaphore_t inflight;
static NSThread *feeder;
static dispatch_semaphore_t feederDone;

int gpu_start(void) {
    @autoreleasepool {
        dev = MTLCreateSystemDefaultDevice();
        if (!dev) { fprintf(stderr, "GPU: no Metal device\n"); return -1; }
        NSError *err = nil;
        id<MTLLibrary> lib = [dev newLibraryWithSource:kSrc options:nil error:&err];
        if (!lib) { fprintf(stderr, "GPU: shader error: %s\n", err.description.UTF8String); return -1; }
        pso = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"sing"] error:&err];
        if (!pso) { fprintf(stderr, "GPU: pipeline error: %s\n", err.description.UTF8String); return -1; }
        queue = [dev newCommandQueue];
        ctlBuf = [dev newBufferWithLength:sizeof(Ctl) options:MTLResourceStorageModeShared];
        outBuf = [dev newBufferWithLength:16 options:MTLResourceStorageModeShared];
        ctl = (Ctl *)ctlBuf.contents;
        atomic_store(&ctl->gate, 0);
        atomic_store(&ctl->tick, 0);
    }

    atomic_store(&running, 1);
    inflight = dispatch_semaphore_create(3);
    feederDone = dispatch_semaphore_create(0);
    feeder = [[NSThread alloc] initWithBlock:^{
        const uint32_t window = 5000;        // µs na jeden command buffer
        uint32_t lastEnd = 0;
        NSUInteger tg = 256;
        MTLSize grid = MTLSizeMake(tg * 8192, 1, 1);  // dużo krótkich grup
        MTLSize group = MTLSizeMake(tg, 1, 1);
        while (atomic_load(&running)) {
            dispatch_semaphore_wait(inflight, DISPATCH_TIME_FOREVER);
            if (!atomic_load(&running)) { dispatch_semaphore_signal(inflight); break; }
            @autoreleasepool {
                uint32_t now = atomic_load(&ctl->tick);
                uint32_t end = (lastEnd > now ? lastEnd : now) + window;
                lastEnd = end;
                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                [enc setComputePipelineState:pso];
                [enc setBuffer:ctlBuf offset:0 atIndex:0];
                [enc setBytes:&end length:sizeof(end) atIndex:1];
                [enc setBuffer:outBuf offset:0 atIndex:2];
                [enc dispatchThreads:grid threadsPerThreadgroup:group];
                [enc endEncoding];
                // Pojedyncze paczki macOS czasem ubija ("Impacting Interactivity") — ignorujemy
                [cb addCompletedHandler:^(id<MTLCommandBuffer> b) {
                    (void)b;
                    dispatch_semaphore_signal(inflight);
                }];
                [cb commit];
            }
        }
        dispatch_semaphore_signal(feederDone);
    }];
    feeder.qualityOfService = NSQualityOfServiceUserInteractive;
    [feeder start];
    return 0;
}

void gpu_update(int gate, uint32_t tick_us) {
    if (!ctl) return;
    atomic_store_explicit(&ctl->gate, (uint32_t)gate, memory_order_relaxed);
    atomic_store_explicit(&ctl->tick, tick_us, memory_order_relaxed);
}

void gpu_stop(void) {
    if (!ctl) return;
    atomic_store(&running, 0);
    atomic_store(&ctl->gate, 0);
    atomic_store(&ctl->tick, 0xFFFFFFFFu);   // wszystkie kernele kończą pętlę
    dispatch_semaphore_signal(inflight);
    dispatch_semaphore_wait(feederDone, DISPATCH_TIME_FOREVER);
    id<MTLCommandBuffer> cb = [queue commandBuffer];   // poczekaj na resztę w kolejce
    [cb commit];
    [cb waitUntilCompleted];
}

const char *gpu_name(void) {
    static char name[128];
    if (dev && !name[0]) snprintf(name, sizeof(name), "%s GPU", dev.name.UTF8String);
    return name[0] ? name : "GPU";
}
