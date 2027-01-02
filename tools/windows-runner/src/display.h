#ifndef HADES_DISPLAY_H
#define HADES_DISPLAY_H

void display_window(int width, int height);
void display_client(int width, int height);
void display_client_size(int *width, int *height);
void display_pointer(int *x, int *y);
void display_size(int *width, int *height);
void display_render_size(int *width, int *height);
int display_set_render_size(int width, int height);

#endif
