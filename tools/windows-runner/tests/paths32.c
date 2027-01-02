// Run only inside a fresh fixture directory. Remove only files created here.
#include <windows.h>

static DWORD exercise(void)
{
    WCHAR tmp[260];
    if (!GetTempFileNameW(L".",L"ph",0,tmp)) return 6;
    if (!MoveFileW(tmp,L"one")) { DeleteFileW(tmp); return 6; }
    if (!MoveFileA("one","two")) { DeleteFileA("one"); return 6; }
    if (!CopyFileA("two","copy",TRUE) || CopyFileW(L"two",L"copy",TRUE) ||
        GetLastError()!=ERROR_FILE_EXISTS || !CopyFileW(L"two",L"copy",FALSE) ||
        CopyFileA("two","two",FALSE) || !DeleteFileA("copy")) return 12;
    // An existing destination must survive the shared-storage fallback.
    if (!GetTempFileNameW(L".",L"ph",0,tmp)) { DeleteFileA("two"); return 11; }
    BOOL replaced=MoveFileW(tmp,L"two");
    BOOL retained=DeleteFileW(tmp);
    if (!DeleteFileA("two") || replaced || !retained) return 11;

    WIN32_FIND_DATAW data;
    HANDLE h=FindFirstFileW(L"*",&data);
    if (h==INVALID_HANDLE_VALUE) return 9;
    unsigned dots=0,parents=0,other=0;
    do {
        if (data.cFileName[0]=='.' && !data.cFileName[1]) dots++;
        else if (data.cFileName[0]=='.' && data.cFileName[1]=='.' && !data.cFileName[2]) parents++;
        else other++;
    } while (FindNextFileW(h,&data));
    DWORD error=GetLastError();
    if (!FindClose(h) || error!=ERROR_NO_MORE_FILES || dots!=1 || parents!=1 || other) return 10;
    ULARGE_INTEGER avail,total,free_bytes;
    if (!GetDiskFreeSpaceExA(NULL,&avail,&total,&free_bytes) || !total.QuadPart ||
        avail.QuadPart>free_bytes.QuadPart || free_bytes.QuadPart>total.QuadPart ||
        !GetDiskFreeSpaceExW(L".",NULL,&total,NULL) || !total.QuadPart) return 13;
    DWORD a,b,c,d;
    if (!GetDiskFreeSpaceA(NULL,&a,&b,&c,&d) || !a || !b || !d ||
        !GetLogicalDrives() || GetDriveTypeA(NULL)<2 || GetDriveTypeW(NULL)<2) return 7;
    return 0;
}

void start(void)
{
    static char cwd[1024],file[260],tmp[260];
    static WCHAR w[1024];
    WCHAR *part;
    DWORD n=GetCurrentDirectoryA(0,NULL);
    if (!n || n>1024 || GetCurrentDirectoryA(n,cwd)!=n-1 ||
        !GetCurrentDirectoryW(1024,w) || !SetCurrentDirectoryW(w)) ExitProcess(1);
    if (!GetFullPathNameW(L".\\local",1024,w,&part) || !part || *part!='l') ExitProcess(2);
    if (!GetTempPathA(260,tmp) || !GetTempFileNameA(".","ph",0,file)) ExitProcess(3);
    DWORD attr=GetFileAttributesA(file);
    if (!DeleteFileA(file) || attr==INVALID_FILE_ATTRIBUTES) ExitProcess(4);
    if (!CreateDirectoryA("paths-fixture",NULL)) ExitProcess(5);
    DWORD code=5;
    if (SetCurrentDirectoryA("paths-fixture")) {
        code=exercise();
        if (!SetCurrentDirectoryA(cwd)) ExitProcess(8);
    }
    if (!RemoveDirectoryW(L"paths-fixture") && !code) code=8;
    ExitProcess(code);
}
