// Host check of the real PE32 process adapter with Windows SDK layouts.
#include <windows.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>

extern int guest32_init_process(const char *);
extern uint32_t guest32_module(const char *,const uint32_t *);
void *guest32_low(uint32_t hint, size_t bytes)
{
    return VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
}
void guest32_unmap(void *base,size_t bytes) { assert(VirtualFree(base,0,MEM_RELEASE)); }
int guest32_track_image(void *base,size_t bytes)
{
    // Only self-built DLLs in the fresh test directory. Their code fits on one page.
    DWORD old;
    return bytes>=8192 && VirtualProtect((BYTE *)base+4096,4096,PAGE_EXECUTE_READ,&old)
        && FlushInstructionCache(GetCurrentProcess(),base,bytes);
}
extern int guest32_start_tls(uint32_t *,int);
extern void guest32_end_tls(int);
static unsigned calls;
uint32_t guest32_notify(uint32_t fn,uint32_t base,uint32_t reason,uint32_t reserved)
{
    if (reason==DLL_PROCESS_ATTACH) calls++;
    return ((DWORD (WINAPI *)(DWORD,DWORD,DWORD))fn)(base,reason,reserved);
}
uint32_t guest32_missing(const char *dll,const char *name) { return 0; }
uint32_t guest32_image(void) { return 0x400000; }
uint32_t guest32_lookup(const char *dll, const char *name)
{
    if (!_stricmp(dll,"kernel32.dll") && !strcmp(name,"GetCurrentProcessId"))
        return (uintptr_t)GetCurrentProcessId;
    return 0;
}
void set_last_error(uint32_t error) { SetLastError(error); }
size_t u2w(const char *s, uint16_t *out, size_t cap)
{
    return MultiByteToWideChar(CP_UTF8,0,s,strlen(s),out,cap);
}

static char launch[MAX_PATH];
const char *kd_game_dir(void) { return launch; }

#define CALL(op,...) guest32_module(#op,(uint32_t[]){__VA_ARGS__})
int main(void)
{
    assert(guest32_init_process("bin/Test Game.exe"));
    uint32_t mod = CALL(LoadLibraryExW,(uintptr_t)L"USER32.dll",0,0);
    assert(mod && CALL(GetModuleHandleA,(uintptr_t)"user32") == mod);
    assert(!CALL(GetProcAddress,mod,123) && GetLastError() == ERROR_PROC_NOT_FOUND);
    for (int i=0;i<32;i++) assert(!CALL(GetProcAddress,mod,(uintptr_t)"OptionalProbe"));
    char system[96];
    WCHAR system_w[96];
    assert(CALL(GetModuleFileNameA,mod,(uintptr_t)system,96)==strlen("C:\\Windows\\System32\\user32.dll"));
    assert(!strcmp(system,"C:\\Windows\\System32\\user32.dll"));
    assert(CALL(GetModuleHandleA,(uintptr_t)system)==mod);
    assert(CALL(GetModuleFileNameW,mod,(uintptr_t)system_w,96)==strlen(system));
    assert(!wcscmp(system_w,L"C:\\Windows\\System32\\user32.dll"));
    system_w[5]=42;
    assert(CALL(GetModuleFileNameW,mod,(uintptr_t)system_w,5)==5 &&
        GetLastError()==ERROR_INSUFFICIENT_BUFFER && !system_w[4] && system_w[5]==42);
    assert(!CALL(GetModuleFileNameA,mod+1,(uintptr_t)system,96));
    assert(CALL(FreeLibrary,mod));
    assert(!CALL(GetModuleFileNameA,mod,(uintptr_t)system,96));
    assert(!CALL(GetModuleHandleA,(uintptr_t)"user32"));
    assert(!CALL(LoadLibraryExA,(uintptr_t)"user32",0,LOAD_LIBRARY_AS_DATAFILE));
    assert(GetLastError() == ERROR_INVALID_PARAMETER);
    assert(!CALL(LoadLibraryA,(uintptr_t)"C:\\private\\Absent\nModule.dll"));
    assert(GetLastError() == ERROR_MOD_NOT_FOUND);
    char *cmd = (char *)CALL(GetCommandLineA,0);
    assert(!strcmp(cmd,"\"C:\\Game\\bin\\Test Game.exe\""));
    assert(!wcscmp((WCHAR *)CALL(GetCommandLineW,0),L"\"C:\\Game\\bin\\Test Game.exe\""));
    cmd[1] = 'X';
    char path[64];
    WCHAR wide[64];
    assert(CALL(GetModuleFileNameA,0,(uintptr_t)path,64) == strlen("C:\\Game\\bin\\Test Game.exe"));
    assert(!strcmp(path,"C:\\Game\\bin\\Test Game.exe"));
    assert(CALL(GetModuleFileNameW,guest32_image(),(uintptr_t)wide,64) == strlen(path));
    assert(!wcscmp(wide,L"C:\\Game\\bin\\Test Game.exe"));
    assert(CALL(GetModuleFileNameW,0,(uintptr_t)wide,3) == 3);
    assert(GetLastError() == ERROR_INSUFFICIENT_BUFFER && !wide[2] && wide[3] == 'G');
    struct { STARTUPINFOW info; DWORD guard; } slot;
    memset(&slot,0xff,sizeof slot);
    CALL(GetStartupInfoW,(uintptr_t)&slot.info);
    assert(slot.info.cb == sizeof slot.info && !slot.info.dwFlags && !slot.info.hStdError);
    assert(slot.guard == 0xffffffff);
    uint32_t slots[96]={0};
    assert(guest32_start_tls(slots,0));
    DWORD n=GetCurrentDirectoryA(sizeof launch,launch);
    if (!n || n>=sizeof launch || !CreateDirectoryA("working",NULL) ||
        !SetCurrentDirectoryA("working")) return 69;
    uint32_t branch=CALL(LoadLibraryA,(uintptr_t)"BRANCH32.dll");
    if (!SetCurrentDirectoryA(launch) || !RemoveDirectoryA("working")) return 71;
    if (!branch) return 70;
    uint32_t leaf=CALL(GetModuleHandleA,(uintptr_t)"leaf32.dll");
    assert(branch && leaf && calls==3);
    assert(CALL(DisableThreadLibraryCalls,branch));
    assert(!CALL(DisableThreadLibraryCalls,leaf));
    assert(!CALL(DisableThreadLibraryCalls,0));
    assert(CALL(GetModuleFileNameA,branch,(uintptr_t)path,sizeof path));
    assert(!strcmp(path,"C:\\Game\\branch32.dll"));
    assert(CALL(GetProcAddress,leaf,7) && !CALL(GetProcAddress,leaf,6));
    uint32_t ready=CALL(GetProcAddress,branch,(uintptr_t)"ready");
    assert(ready && ready==CALL(GetProcAddress,leaf,(uintptr_t)"leaf_ready"));
    assert(((int (*)(void))ready)()==3);
    assert(slots[1] && *(uint32_t *)slots[1]==37);
    assert(CALL(FreeLibrary,branch) && !CALL(GetModuleHandleA,(uintptr_t)"branch32.dll"));
    guest32_end_tls(0);
    return 0;
}
