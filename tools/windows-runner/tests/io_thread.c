// Run in an empty scratch directory. Never overwrite an existing file.
#include <windows.h>
#define CHECK(x,n) do { if (!(x)) ExitProcess(n); } while (0)

static DWORD tls;
static DWORD WINAPI worker(void *arg)
{
    if (TlsGetValue(tls) || GetLastError() || !TlsSetValue(tls,arg) || TlsGetValue(tls) != arg)
        return 1;
    *(volatile DWORD *)arg = 0x12345678;
    return 42;
}

void start(void)
{
    DWORD *p = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(p && !*p, 1);
    tls = TlsAlloc();
    CHECK(tls != TLS_OUT_OF_INDEXES && TlsSetValue(tls,p+1), 16);
    HANDLE thread = CreateThread(NULL, 0, worker, p, 0, NULL);
    CHECK(thread && WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0, 2);
    DWORD rc, n;
    CHECK(GetExitCodeThread(thread, &rc) && rc == 42 && *p == 0x12345678, 3);
    CHECK(TlsGetValue(tls) == p+1 && TlsFree(tls), 17);
    CHECK(CloseHandle(thread), 4);
    HANDLE file = CreateFileW(L"ph-i386-test.tmp", GENERIC_READ | GENERIC_WRITE, 0, NULL,
        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(file != INVALID_HANDLE_VALUE, 5);
    CHECK(WriteFile(file, p, 4, &n, NULL) && n == 4, 6);
    CHECK(SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0, 7);
    *p = 0;
    CHECK(ReadFile(file, p, 4, &n, NULL) && n == 4 && *p == 0x12345678, 8);
    CHECK(CloseHandle(file), 11);
    file = CreateFileA("ph-i386-test.tmp", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE && GetFileType(file) == FILE_TYPE_DISK, 12);
    DWORD high = 42;
    LARGE_INTEGER size, offset;
    CHECK(GetFileSize(file,&high) == 4 && !high && GetFileSizeEx(file,&size) && size.QuadPart == 4, 13);
    offset.QuadPart = -2;
    CHECK(SetFilePointerEx(file,offset,&size,FILE_END) && size.QuadPart == 2, 14);
    *p = 0;
    CHECK(ReadFile(file,p,2,&n,NULL) && n == 2 && *p == 0x1234, 15);
    CHECK(CloseHandle(file) && DeleteFileW(L"ph-i386-test.tmp"), 9);
    CHECK(VirtualFree(p, 0, MEM_RELEASE), 10);
    ExitProcess(0);
}
