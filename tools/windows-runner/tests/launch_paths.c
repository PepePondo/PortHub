// CRT-free. Emit only the exit status, never a path or command line.
#include <windows.h>

#define CHECK(test, code) do { if (!(test)) ExitProcess(code); } while (0)
void start(void)
{
    char a[512], short_a[5] = {1,1,1,1,1};
    WCHAR w[512], short_w[5] = {1,1,1,1,1};
    DWORD len = GetModuleFileNameW(NULL, w, 512);
    CHECK(len > 4 && len < 512 && !w[len], 1);
    SetLastError(0);
    CHECK(GetModuleFileNameW(NULL, short_w, 4) == 4, 2);
    CHECK(GetLastError() == ERROR_INSUFFICIENT_BUFFER, 3);
    CHECK(!short_w[3] && short_w[4] == 1, 4);
    CHECK(GetModuleFileNameW(NULL, w, len + 1) == len && !w[len], 5);
    CHECK(GetModuleFileNameA(NULL, a, 512) > 4, 6);
    SetLastError(0);
    CHECK(GetModuleFileNameA(NULL, short_a, 4) == 4, 7);
    CHECK(GetLastError() == ERROR_INSUFFICIENT_BUFFER, 8);
    CHECK(!short_a[3] && short_a[4] == 1, 9);
    DWORD need = GetCurrentDirectoryA(0, NULL);
    CHECK(need > 1 && need <= 512, 10);
    CHECK(GetCurrentDirectoryA(1, a) == need, 11);
    CHECK(GetCurrentDirectoryA(need, a) == need - 1 && !a[need-1], 12);
    need = GetCurrentDirectoryW(0, NULL);
    CHECK(need > 1 && need <= 512, 13);
    CHECK(GetCurrentDirectoryW(1, w) == need, 14);
    CHECK(GetCurrentDirectoryW(need, w) == need - 1 && !w[need-1], 15);
    ExitProcess(0);
}
