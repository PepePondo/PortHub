#include <windows.h>
static int found;
static BOOL CALLBACK check(LPSTR lc)
{
    if (lc[0]=='0' && lc[5]=='4' && lc[7]=='9') found=1;
    return TRUE;
}
static DWORD WINAPI leave(void *p)
{
    ExitThread(73);
}
void start(void)
{
    if (!EnumSystemLocalesA(check,LCID_SUPPORTED) || !found ||
        !IsValidLocale(0x409,LCID_SUPPORTED)) ExitProcess(1);
    char buf[128];
    DWORD n=ExpandEnvironmentStringsA("%SystemDrive%\\%PH_ABSENT_TEST%",buf,sizeof buf);
    if (!n || n>sizeof buf || buf[1]!=':' || buf[3]!='%') ExitProcess(2);
    MEMORYSTATUS s;
    GlobalMemoryStatus(&s);
    if (s.dwLength!=sizeof s || !s.dwTotalPhys || s.dwMemoryLoad>100) ExitProcess(3);
    DWORD rc;
    if (!GetExitCodeProcess(GetCurrentProcess(),&rc) || rc!=STILL_ACTIVE) ExitProcess(4);
    HANDLE h=CreateThread(NULL,0,leave,NULL,0,NULL);
    if (!h || WaitForSingleObject(h,5000) || !GetExitCodeThread(h,&rc) || rc!=73 ||
        !CloseHandle(h)) ExitProcess(5);
    ExitProcess(0);
}
