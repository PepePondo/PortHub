#include <windows.h>
void start(void)
{
    char cwd[1024],file[260],tmp[260];
    WCHAR w[1024],*part;
    DWORD n=GetCurrentDirectoryA(0,NULL);
    if (!n || n>1024 || GetCurrentDirectoryA(n,cwd)!=n-1 ||
        !GetCurrentDirectoryW(1024,w) || !SetCurrentDirectoryW(w)) ExitProcess(1);
    if (!GetFullPathNameW(L".\\local",1024,w,&part) || !part || *part!='l') ExitProcess(2);
    if (!GetTempPathA(260,tmp) || !GetTempFileNameA(".","ph",0,file)) ExitProcess(3);
    if (GetFileAttributesA(file)==INVALID_FILE_ATTRIBUTES || !DeleteFileA(file)) ExitProcess(4);
    if (!CreateDirectoryA("paths-fixture",NULL) || !SetCurrentDirectoryA("paths-fixture")) ExitProcess(5);
    if (!GetTempFileNameW(L".",L"ph",0,w) || !MoveFileW(w,L"one") ||
        !MoveFileA("one","two") || !DeleteFileA("two")) ExitProcess(6);
    static WIN32_FIND_DATAW data;
    HANDLE h=FindFirstFileW(L"*",&data);
    if (h==INVALID_HANDLE_VALUE) ExitProcess(9);
    while (FindNextFileW(h,&data)) {}
    if (GetLastError()!=ERROR_NO_MORE_FILES || !FindClose(h)) ExitProcess(10);
    DWORD a,b,c,d;
    if (!GetDiskFreeSpaceA(NULL,&a,&b,&c,&d) || !a || !b || !d ||
        !GetLogicalDrives() || GetDriveTypeA(NULL)<2 || GetDriveTypeW(NULL)<2) ExitProcess(7);
    if (!SetCurrentDirectoryA(cwd) || !RemoveDirectoryW(L"paths-fixture")) ExitProcess(8);
    ExitProcess(0);
}
