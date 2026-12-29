#pragma once
#include <stdint.h>

// UCRT process-wide callbacks. DLL-local onexit tables remain separate.
void kd_register_tls_dtor(void *fn);
int kd_atexit(void *fn);
int kd_at_quick_exit(void *fn);
void kd_cexit(void);
void kd_c_exit(void);
void kd_exit(int code);
void kd_quick_exit(int code);

typedef struct {
    const char *message;
    uint8_t owned;
} kd_exception_data;
void kd_exception_copy(const kd_exception_data *from, kd_exception_data *to);
void kd_exception_destroy(kd_exception_data *data);
void *kd_set_purecall_handler(void *handler);
void *kd_set_invalid_parameter_handler(void *handler);
_Noreturn void kd_purecall(void);
_Noreturn void kd_invalid_parameter(void);
