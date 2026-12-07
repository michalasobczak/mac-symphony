// gpu.m — the GPU (Metal) pulsing in step with the CPU.
//
// A compute kernel keeps reading a "gate" flag in shared (unified) memory.
// gate=1: it runs FMA at full power; gate=0: it idles in an empty loop.
// A CPU thread flips the flag at the frequency of the note. Each thread lives
// at most SLICE_US µs and each command buffer covers a 5 ms window, queued
// ahead of time, so macOS can still draw the screen and the tone has no gaps.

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
    // 8 independent float4 chains keep the ALUs busy (spec 0005)
    const float b = 0.999999f, c = 1e-7f;
    float4 v[8];
    for (int k = 0; k < 8; k++) v[k] = float4(float(id) * 1e-6f + float(k));
    // Each thread lives at most SLICE_US µs, then yields to the next groups,
    // so macOS can fit in screen drawing (otherwise it kills the kernel).
    uint start = atomic_load_explicit(&ctl->tick, memory_order_relaxed);
    uint slice_end = min(start + SLICE_US, end_tick);
    for (uint it = 0; it < 2000000u; it++) {       // safety cap
        uint now = atomic_load_explicit(&ctl->tick, memory_order_relaxed);
        if (now >= slice_end) break;
        if (atomic_load_explicit(&ctl->gate, memory_order_relaxed)) {
            for (int r = 0; r < 32; r++)
                for (int k = 0; k < 8; k++) v[k] = fma(v[k], b, c);
        }
    }
    float4 s = 0;
    for (int k = 0; k < 8; k++) s += v[k];
    if (dot(s, 1) == 12345.0f) out[0] = s.x;     // keeps the compiler from removing the work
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
        const uint32_t window = 5000;        // µs per command buffer
        uint32_t lastEnd = 0;
        NSUInteger tg = 256;
        MTLSize grid = MTLSizeMake(tg * 8192, 1, 1);  // many short-lived groups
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
                // macOS sometimes drops a batch ("Impacting Interactivity"); harmless, ignored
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
    atomic_store(&ctl->tick, 0xFFFFFFFFu);   // every kernel leaves its loop
    dispatch_semaphore_signal(inflight);
    dispatch_semaphore_wait(feederDone, DISPATCH_TIME_FOREVER);
    id<MTLCommandBuffer> cb = [queue commandBuffer];   // wait for the rest of the queue
    [cb commit];
    [cb waitUntilCompleted];
}

const char *gpu_name(void) {
    static char name[128];
    if (dev && !name[0]) snprintf(name, sizeof(name), "%s GPU", dev.name.UTF8String);
    return name[0] ? name : "GPU";
}
