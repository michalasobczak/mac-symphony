#pragma once
#include <stdint.h>

int gpu_start(void);                        // 0 = OK
void gpu_update(int gate, uint32_t tick_us); // wołane w kółko przez wątek "dyrygenta"
void gpu_stop(void);
