// Check module identity, a callable stdcall gate, and failure on a missing name.
#include <windows.h>
typedef DWORD (WINAPI *get_pid)(void);
static BOOL WINAPI output(GUID *id,char *label,char *driver,void *context)
{
    if (!id && label && *label && driver) ++*(unsigned *)context;
    return FALSE;
}
typedef HRESULT (WINAPI *enumerate)(BOOL (WINAPI *)(GUID *,char *,char *,void *),void *);
void start(void)
{
    static STARTUPINFOA info;
    static WCHAR path[MAX_PATH];
    GetStartupInfoA(&info);
    if (info.cb != sizeof info || !*GetCommandLineA() || !*GetCommandLineW()) ExitProcess(8);
    if (!GetModuleFileNameW(NULL,path,MAX_PATH) || !path[0]) ExitProcess(9);
    HMODULE extra = LoadLibraryExA("kernel32.dll",NULL,0);
    if (!extra || !FreeLibrary(extra)) ExitProcess(10);
    HMODULE mod = LoadLibraryA("KeRnEl32.dll");
    if (!mod || mod != GetModuleHandleW(L"kernel32.dll")) ExitProcess(1);
    if (!GetModuleFileNameW(mod,path,MAX_PATH) || GetModuleHandleW(path)!=mod) ExitProcess(11);
    static char narrow[MAX_PATH];
    if (!GetModuleFileNameA(mod,narrow,MAX_PATH) || GetModuleHandleA(narrow)!=mod) ExitProcess(12);
    get_pid pid = (get_pid)GetProcAddress(mod, "GetCurrentProcessId");
    if (!pid || pid() != GetCurrentProcessId()) ExitProcess(2);
    if (GetProcAddress(mod, "PortHubAbsentExport") || GetLastError() != ERROR_PROC_NOT_FOUND)
        ExitProcess(3);
    LARGE_INTEGER freq, begin, end;
    FILETIME utc = {0};
    GetSystemTimeAsFileTime(&utc);
    if (!utc.dwHighDateTime || !QueryPerformanceFrequency(&freq) || freq.QuadPart <= 0) ExitProcess(5);
    if (!QueryPerformanceCounter(&begin)) ExitProcess(6);
    Sleep(2);
    if (!QueryPerformanceCounter(&end) || end.QuadPart <= begin.QuadPart) ExitProcess(7);
    if (!FreeLibrary(mod)) ExitProcess(4);
    HMODULE ws=LoadLibraryA("ws2_32.dll");
    typedef WORD (WINAPI *convert)(WORD);
    convert swap=(convert)GetProcAddress(ws,MAKEINTRESOURCEA(9));
    if (!ws || !swap || swap(0x1234)!=0x3412 || swap!=(convert)GetProcAddress(ws,"htons") ||
        !GetProcAddress(ws,MAKEINTRESOURCEA(115)) || !FreeLibrary(ws)) ExitProcess(15);
    HMODULE sound=LoadLibraryA("dsound.dll");
    unsigned calls=0;
    enumerate devices=(enumerate)GetProcAddress(sound,MAKEINTRESOURCEA(2));
    if (!devices || devices!=(enumerate)GetProcAddress(sound,"DirectSoundEnumerateA") ||
        devices(output,&calls)!=S_OK || calls!=1) ExitProcess(14);
    if (!sound || !GetProcAddress(sound,"DirectSoundCreate8") ||
        GetProcAddress(sound,MAKEINTRESOURCEA(11))!=GetProcAddress(sound,"DirectSoundCreate8") ||
        !GetProcAddress(sound,"DirectSoundCreate") ||
        GetProcAddress(sound,MAKEINTRESOURCEA(1))!=GetProcAddress(sound,"DirectSoundCreate") ||
        !FreeLibrary(sound)) ExitProcess(13);
    ExitProcess(0);
}
