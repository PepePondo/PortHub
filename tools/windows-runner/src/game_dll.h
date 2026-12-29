#pragma once
#include "bx.h"

// One set per game process. Only the recipe supplies paths, never guest code.
int kd_libraries_prepare(const char *root, const char *list);
int kd_libraries_register(void);
int kd_libraries_attach(void);
void kd_libraries_thread(uint32_t reason);
int kd_disable_thread_calls(void *handle);
void kd_loader_enter(void);
void kd_loader_leave(void);
void shim_call_image_callbacks(uint8_t *base, uint32_t reason);

// 0 = use normal shim lookup, 1 = guest address, -1 = declared but unavailable.
int kd_library_import(const char *dll, const char *name, void **target);
void *kd_library_handle(const char *name);
void *kd_library_containing(uintptr_t address);
const char *kd_library_path(void *handle);
pe_image_t *kd_library_image(void *handle);

int kd_reserved_library(const char *name);
int pe_load_dll(int fd, const char *path, pe_image_t *img);
