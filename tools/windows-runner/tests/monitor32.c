#include <windows.h>
void start(void)
{
    static struct { DEVMODEA mode; DWORD guard; } d;
    d.guard=0x12345678;
    d.mode.dmSize=sizeof d.mode;
    HMONITOR monitor=MonitorFromWindow(GetDesktopWindow(),MONITOR_DEFAULTTOPRIMARY);
    if (!monitor) ExitProcess(1);
    MONITORINFOEXA info={.cbSize=sizeof info};
    if (!GetMonitorInfoA(monitor,(MONITORINFO *)&info) || !info.szDevice[0] ||
        !(info.dwFlags&MONITORINFOF_PRIMARY)) ExitProcess(3);
    if (!EnumDisplaySettingsA(info.szDevice,ENUM_CURRENT_SETTINGS,&d.mode) ||
        !d.mode.dmPelsWidth || !d.mode.dmPelsHeight || !d.mode.dmBitsPerPel ||
        d.guard!=0x12345678) ExitProcess(2);
    ExitProcess(0);
}
