#include <windows.h>
void start(void)
{
    static struct { DEVMODEA mode; DWORD guard; } d;
    d.guard=0x12345678;
    d.mode.dmSize=sizeof d.mode;
    if (!MonitorFromWindow(GetDesktopWindow(),MONITOR_DEFAULTTOPRIMARY)) ExitProcess(1);
    if (!EnumDisplaySettingsA(NULL,ENUM_CURRENT_SETTINGS,&d.mode) ||
        !d.mode.dmPelsWidth || !d.mode.dmPelsHeight || !d.mode.dmBitsPerPel ||
        d.guard!=0x12345678) ExitProcess(2);
    ExitProcess(0);
}
