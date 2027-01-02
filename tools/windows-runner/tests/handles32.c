#include <windows.h>
void start(void)
{
    HANDLE h=CreateFileA("handle-test.tmp",GENERIC_READ|GENERIC_WRITE,0,0,CREATE_NEW,0,0);
    struct { HANDLE h; DWORD guard; } copy={0,123};
    if (h==INVALID_HANDLE_VALUE || !DuplicateHandle(GetCurrentProcess(),h,GetCurrentProcess(),
        &copy.h,0,FALSE,DUPLICATE_SAME_ACCESS) || copy.guard!=123 || !CloseHandle(copy.h)) ExitProcess(1);
    BY_HANDLE_FILE_INFORMATION info;
    if (SetFilePointer(h,64,NULL,FILE_BEGIN)!=64 || !SetEndOfFile(h) ||
        !GetFileInformationByHandle(h,&info) || info.nFileSizeLow!=64) ExitProcess(2);
    FILETIME created,accessed,written;
    if (!GetFileTime(h,&created,&accessed,&written) ||
        created.dwLowDateTime!=info.ftCreationTime.dwLowDateTime ||
        created.dwHighDateTime!=info.ftCreationTime.dwHighDateTime ||
        accessed.dwLowDateTime!=info.ftLastAccessTime.dwLowDateTime ||
        accessed.dwHighDateTime!=info.ftLastAccessTime.dwHighDateTime ||
        !GetFileTime(h,NULL,NULL,&written) ||
        written.dwLowDateTime!=info.ftLastWriteTime.dwLowDateTime ||
        written.dwHighDateTime!=info.ftLastWriteTime.dwHighDateTime ||
        GetFileTime(INVALID_HANDLE_VALUE,NULL,NULL,&written) ||
        GetLastError()!=ERROR_INVALID_HANDLE) ExitProcess(8);
    if (!LockFile(h,0,0,4,0) || !UnlockFile(h,0,0,4,0)) ExitProcess(3);
    HANDLE m=CreateFileMappingA(h,NULL,PAGE_READWRITE,0,0,NULL);
    DWORD *p=MapViewOfFile(m,FILE_MAP_WRITE,0,0,0);
    if (!m || !p || !CloseHandle(m)) ExitProcess(4);
    *p=42;
    if (!UnmapViewOfFile(p) || SetFilePointer(h,0,NULL,FILE_BEGIN)) ExitProcess(5);
    DWORD n,v;
    if (!ReadFile(h,&v,4,&n,NULL) || n!=4 || v!=42 || !CloseHandle(h) ||
        !DeleteFileW(L"handle-test.tmp")) ExitProcess(6);
    HANDLE r,w;
    if (!CreatePipe(&r,&w,NULL,0) || !WriteFile(w,&v,4,&n,NULL) ||
        !PeekNamedPipe(r,NULL,0,NULL,&n,NULL) || n!=4 ||
        !ReadFile(r,&v,4,&n,NULL) || v!=42 || !CloseHandle(r) || !CloseHandle(w)) ExitProcess(7);
    ExitProcess(0);
}
