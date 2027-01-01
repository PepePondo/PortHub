#include <windows.h>
__declspec(dllimport) int leaf_value(void);
__declspec(dllimport) int leaf_ready(void);
static int attached;
BOOL WINAPI entry(HINSTANCE h,DWORD reason,void *reserved)
{
    if (reason==DLL_PROCESS_ATTACH) attached=1;
    if (reason==DLL_THREAD_ATTACH || reason==DLL_THREAD_DETACH) attached=0;
    return attached;
}
int branch_value(void) { return attached && leaf_ready() ? leaf_value()+5 : -1; }
