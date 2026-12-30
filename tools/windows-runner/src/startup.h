#pragma once
#include <stdint.h>

// The executable is relative to the game folder. Keep the original path for
// Android file operations and present a Windows path to the guest.
int kd_startup(const char *exe, const char *args);
const char *kd_module_path(void);
char *kd_command_line(void);
uint16_t *kd_command_line_w(void);
uint16_t **kd_command_argv(const uint16_t *line, int *count);
char *kd_winmain_args(void);
int kd_configure_argv(int mode);
int *kd_argc(void);
char ***kd_argv(void);
int *kd_commode(void);
int *kd_fmode(void);
int kd_set_fmode(int mode);
int kd_set_new_mode(int mode);
int kd_query_new_mode(void);
void kd_set_app_type(int type);
int kd_get_app_type(void);
int kd_configthreadlocale(int mode);
