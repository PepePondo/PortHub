#pragma once
#include <stddef.h>
#include <stdint.h>

/* Enables Hor+/Vert+ widescreen scaling for the current window size:
 * patches the game UI resources in [root] and prepares the engine patch. */
int widescreen_prepare(const char *root, int screen_width, int screen_height);
int widescreen_active(void);
/* Applies the prepared in-memory patches to the loaded EngineWin64sv image. */
int widescreen_patch_engine(uint8_t *base, size_t size);
/* Puts the original UI resources back where ours are. */
void widescreen_restore_files(const char *root);
void widescreen_describe(int *screen_width, int *screen_height, int *virtual_width, int *virtual_height);
