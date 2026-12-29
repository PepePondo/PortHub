#ifndef HADES_DISPLAY_H
#define HADES_DISPLAY_H

void display_window(int width, int height);
void display_size(int *width, int *height);
void display_render_size(int *width, int *height);
void display_to_game(float *x, float *y);
int display_set_render_size(int width, int height);

#endif
