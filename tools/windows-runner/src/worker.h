#pragma once
#include <stdint.h>

_Noreturn void kd_exit_thread(uint64_t code);
int kd_spawn_callback(void *(*fn)(void *), void *arg);
