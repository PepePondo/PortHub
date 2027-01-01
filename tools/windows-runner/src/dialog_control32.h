#pragma once
#include <stdint.h>

enum { DIALOG_CONTROLS32=24, DIALOG_TEXT32=256, DIALOG_ROWS32=128 };
typedef struct {
    uint32_t style;
    uint16_t id,kind,text[DIALOG_TEXT32];
} control32;
typedef struct {
    uint32_t handle,owner,proc,focus,result;
    int ended,hidden,count,rows,selection;
    uint16_t title[DIALOG_TEXT32];
    control32 items[DIALOG_CONTROLS32];
    uint16_t strings[DIALOG_ROWS32][DIALOG_TEXT32];
} dialog32;
