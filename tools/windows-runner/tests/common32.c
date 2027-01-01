#include <windows.h>
#include <commctrl.h>
#include <stdint.h>
#ifdef HOST_COMMON
#include "../src/basic32.c"
void set_last_error(uint32_t e) { SetLastError(e); }
#define CALL(fn,...) guest32_common(#fn,(uint32_t[]){__VA_ARGS__})
int main(void)
{
    uint32_t printer=42;
    if (CALL(OpenPrinterA,0,(uintptr_t)&printer,0) || printer || GetLastError()!=1801 ||
        CALL(ClosePrinter,0) || CALL(DocumentPropertiesA,0,0,0,0,0,0)!=UINT32_MAX) ExitProcess(1);
    uint32_t list=CALL(ImageList_Create,16,24,0,1,1);
    int w,h;
    if (!list || !CALL(ImageList_GetIconSize,list,(uintptr_t)&w,(uintptr_t)&h) ||
        w!=16 || h!=24 || !CALL(ImageList_Destroy,list) || CALL(ImageList_Destroy,list)) ExitProcess(2);
#else
void start(void)
{
    HMODULE dll=LoadLibraryA("comctl32.dll");
    void (WINAPI *init)(void)=(void *)GetProcAddress(dll,(LPCSTR)17);
    if (!init) ExitProcess(3);
    init();
    HIMAGELIST list=ImageList_Create(16,24,ILC_COLOR,1,1);
    int w,h;
    if (!list || !ImageList_GetIconSize(list,&w,&h) || w!=16 || h!=24 ||
        !ImageList_Destroy(list)) ExitProcess(4);
#endif
    ExitProcess(0);
}
