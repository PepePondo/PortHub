#include <windows.h>
static int attached, notified;
static DWORD index32;
__attribute__((section(".tls"))) DWORD initial[2]={37,0};
static void NTAPI notify(void *module,DWORD reason,void *unused)
{
    if (reason==DLL_PROCESS_ATTACH) notified=2;
}
static const PIMAGE_TLS_CALLBACK callbacks[]={notify,NULL};
const IMAGE_TLS_DIRECTORY32 _tls_used = {
    (DWORD)initial,(DWORD)(initial+2),(DWORD)&index32,(DWORD)callbacks,0,0x00300000
};
BOOL WINAPI entry(HINSTANCE h,DWORD reason,void *reserved)
{
    if (reason==DLL_PROCESS_ATTACH) attached=GetCurrentProcessId()!=0;
    return TRUE;
}
int leaf_value(void)
{
    DWORD **slots;
    __asm__ volatile("movl %%fs:0x2c,%0":"=r"(slots));
    DWORD *data=slots[index32];
    return attached && !data[1] ? (*data)++ : -1;
}
int leaf_ready(void) { return attached + notified; }
