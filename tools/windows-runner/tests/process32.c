// Host check of the real PE32 process adapter with Windows SDK layouts.
#include <windows.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>

extern int guest32_init_process(const char *);
extern uint32_t guest32_module(const char *,const uint32_t *);
void *guest32_low(uint32_t hint, size_t bytes) { return calloc(1,bytes); }
uint32_t guest32_image(void) { return 0x400000; }
uint32_t guest32_lookup(const char *dll, const char *name) { return 0; }
void set_last_error(uint32_t error) { SetLastError(error); }
size_t u2w(const char *s, uint16_t *out, size_t cap)
{
    return MultiByteToWideChar(CP_UTF8,0,s,strlen(s),out,cap);
}

#define CALL(op,...) guest32_module(#op,(uint32_t[]){__VA_ARGS__})
int main(void)
{
    assert(guest32_init_process("bin/Test Game.exe"));
    uint32_t mod = CALL(LoadLibraryExW,(uintptr_t)L"USER32.dll",0,0);
    assert(mod && CALL(GetModuleHandleA,(uintptr_t)"user32") == mod);
    assert(!CALL(GetProcAddress,mod,123) && GetLastError() == ERROR_PROC_NOT_FOUND);
    assert(CALL(FreeLibrary,mod));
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
    return 0;
}
