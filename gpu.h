#pragma once
#include <stdint.h>

int gpu_start(void);                        // 0 = OK
void gpu_update(int gate, uint32_t tick_us); // called continuously by the conductor thread
void gpu_stop(void);
const char *gpu_name(void);                 // e.g. "Apple M1 Pro GPU"
