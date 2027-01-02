// Each listed function accepts only DWORDs, guest buffers or small handle
// table indices. A native pointer or a 64-bit result needs its own adapter.
#define IMPORTS(X) \
    X(QueryPerformanceCounter, 1) \
    X(QueryPerformanceFrequency, 1) \
    X(TlsAlloc, 0) \
    X(TlsSetValue, 2) \
    X(TlsGetValue, 1) \
    X(TlsFree, 1) \
    X(SleepEx, 2) \
    X(Sleep, 1) \
    X(CreateFileA, 7) \
    X(GetFileSize, 2) \
    X(GetFileSizeEx, 2) \
    X(GetFileType, 1) \
    X(CreateFileW, 7) \
    X(DeleteFileW, 1) \
    X(SetFilePointer, 4) \
    X(GetCurrentThread, 0) \
    X(SetEvent, 1) \
    X(ResetEvent, 1) \
    X(CreateThread, 6) \
    X(WaitForSingleObject, 2) \
    X(GetExitCodeThread, 2) \
    X(CloseHandle, 1) \
    X(GetCurrentThreadId, 0) \
    X(GetCurrentProcess, 0) \
    X(IsDebuggerPresent, 0) \
    X(GetCurrentProcessId, 0) \
    X(GetLastError, 0) \
    X(SetLastError, 1) \
    X(ExitProcess, 1)

typedef struct {
    const char *name;
    unsigned words; // DWORD slots, including both halves of by-value 64-bit arguments
    void *fn;
    const char *dll;
    const char *target;
    uint32_t (*adapter)(const char *, const uint32_t *);
    enum { STDCALL32, CDECL32 } convention;
    unsigned wide_mask; // bit i marks the low slot of a 64-bit argument
} entry32;
extern uint32_t guest32_memory(const char *,const uint32_t *);
#define DESCRIBE(name, n) {#name, n, NULL, "kernel32.dll", #name, NULL},
extern uint32_t user32_guest(const char *, const uint32_t *);
#define USER(fn,n) {#fn, n, NULL, "user32.dll", NULL, user32_guest}
extern uint32_t guest32_wave(const char *, const uint32_t *);
#define WAVE(fn,n) {#fn, n, NULL, "winmm.dll", NULL, guest32_wave}
extern uint32_t guest32_dx(const char *, const uint32_t *);
#define COM32(fn,n) {fn, n, NULL, NULL, NULL, guest32_dx}
#define METHOD(type, name, slot, words) COM32(#type "." #name, words),
extern uint32_t guest32_module(const char *, const uint32_t *);
extern void guest32_imported(const char *);
#define MODULE(fn,n) {#fn, n, NULL, "kernel32.dll", NULL, guest32_module}
extern uint32_t guest32_di(const char *, const uint32_t *);
#define DI(type,fn,slot,n) {#type "." #fn, n, NULL, NULL, NULL, guest32_di},
extern uint32_t guest32_winsock(const char *,const uint32_t *);
extern uint32_t guest32_ds_enum(const char *,const uint32_t *);
extern uint32_t guest32_ds(const char *, const uint32_t *);
#define DS(type,fn,slot,n) {#type "." #fn, n, NULL, NULL, NULL, guest32_ds},
extern uint32_t guest32_exception(const char *,const uint32_t *);
#define SEH32(fn,n) {#fn,n,NULL,"kernel32.dll",NULL,guest32_exception}
extern uint32_t guest32_services(const char *,const uint32_t *);
#define SERVICE(lib,fn,n) {#fn,n,NULL,#lib ".dll",NULL,guest32_services}
extern uint32_t guest32_heap(const char *,const uint32_t *);
#define HEAP32(fn,n) {#fn,n,NULL,"kernel32.dll",NULL,guest32_heap}
extern uint32_t guest32_startup(const char *,const uint32_t *);
#define START32(fn,n) {#fn,n,NULL,"kernel32.dll",NULL,guest32_startup}
extern uint32_t guest32_environment(const char *,const uint32_t *);
#define ENV32(fn,n) {#fn,n,NULL,"kernel32.dll",NULL,guest32_environment}
extern uint32_t guest32_sync(const char *,const uint32_t *);
#define SYNC32(fn,n) {#fn,n,NULL,"kernel32.dll",NULL,guest32_sync}
extern uint32_t guest32_gdi(const char *,const uint32_t *);
#define GDI32(fn,n) {#fn,n,NULL,"gdi32.dll",NULL,guest32_gdi}
extern uint32_t guest32_basic(const char *,const uint32_t *);
extern uint32_t guest32_registry(const char *,const uint32_t *);
extern uint32_t guest32_common(const char *,const uint32_t *);
extern uint32_t guest32_files(const char *,const uint32_t *);
extern uint32_t guest32_profile(const char *,const uint32_t *);
extern uint32_t guest32_paths(const char *,const uint32_t *);
extern uint32_t guest32_handles(const char *,const uint32_t *);
extern uint32_t guest32_runtime(const char *,const uint32_t *);
extern uint32_t guest32_calendar(const char *,const uint32_t *);
extern uint32_t guest32_crt(const char *,const uint32_t *);
extern uint32_t guest32_math(const char *,const uint32_t *);
extern uint32_t guest32_vararg(const char *,const uint32_t *);
extern uint32_t guest32_jump(const char *,const uint32_t *);
extern uint32_t guest32_temp(const char *,const uint32_t *);
extern uint32_t guest32_frames(const char *,const uint32_t *);
static entry32 api[] = {
    {"_except_handler3",4,NULL,"msvcrt.dll",NULL,guest32_frames,CDECL32},
    {"__CxxFrameHandler",4,NULL,"msvcrt.dll",NULL,guest32_frames,CDECL32},
    {"exit",1,NULL,"msvcrt.dll",NULL,guest32_runtime,CDECL32},
    {"_purecall",0,NULL,"msvcrt.dll",NULL,guest32_runtime,CDECL32},
    {"?terminate@@YAXXZ",0,NULL,"msvcrt.dll",NULL,guest32_runtime,CDECL32},
    {"_tempnam",2,NULL,"msvcrt.dll",NULL,guest32_temp,CDECL32},
    {"_setjmp3",2,NULL,"msvcrt.dll",NULL,guest32_jump,CDECL32},
    {"longjmp",2,NULL,"msvcrt.dll",NULL,guest32_jump,CDECL32},
    {"sscanf",2,NULL,"msvcrt.dll",NULL,guest32_vararg,CDECL32},
    {"_vsnprintf",4,NULL,"msvcrt.dll",NULL,guest32_vararg,CDECL32},
    {"atof",1,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIcosh",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIexp",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIsinh",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CItanh",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_fpclass",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_isnan",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"floor",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"ldexp",3,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"frexp",3,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_clearfp",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIsqrt",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"ceil",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_controlfp",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIasin",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_finite",2,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIacos",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIfmod",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"modf",3,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_CIpow",0,NULL,"msvcrt.dll",NULL,guest32_math,CDECL32},
    {"_adjust_fdiv",0,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_initterm",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"srand",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"atol",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_ultoa",3,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"wcstombs",3,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"rand",0,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"isxdigit",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"strchr",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"isalnum",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"isalpha",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"toupper",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"tolower",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"atoi",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_strtime",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_strdate",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"isspace",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"isdigit",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"wcslen",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"calloc",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"realloc",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"malloc",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"setlocale",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_strdup",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"free",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"memmove",3,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"qsort",4,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"_stricmp",2,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"iswspace",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"iswalpha",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"iswdigit",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"iswpunct",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"??2@YAPAXI@Z",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"??3@YAXPAX@Z",1,NULL,"msvcrt.dll",NULL,guest32_crt,CDECL32},
    {"GetTimeFormatA",6,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"GetDateFormatA",6,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"GetTimeZoneInformation",1,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"FileTimeToDosDateTime",3,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"DosDateTimeToFileTime",3,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"FileTimeToSystemTime",2,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"FileTimeToLocalFileTime",2,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"LocalFileTimeToFileTime",2,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"SystemTimeToFileTime",2,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"GetLocalTime",1,NULL,"kernel32.dll",NULL,guest32_calendar},
    {"ExitThread",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GetExitCodeProcess",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"CreateProcessA",10,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"CreateProcessW",10,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GetConsoleCP",0,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GetConsoleOutputCP",0,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"SetConsoleCtrlHandler",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"ReadConsoleA",5,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"ReadConsoleW",5,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"WriteConsoleA",5,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"WriteConsoleW",5,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GetConsoleMode",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"SetConsoleMode",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"ReadConsoleInputA",4,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"ReadConsoleInputW",4,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"PeekConsoleInputA",4,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GetNumberOfConsoleInputEvents",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"Beep",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"SetLocalTime",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"OutputDebugStringA",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"GlobalMemoryStatus",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"IsProcessorFeaturePresent",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"IsDBCSLeadByte",1,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"IsDBCSLeadByteEx",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"IsValidLocale",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"EnumSystemLocalesA",2,NULL,"kernel32.dll",NULL,guest32_runtime},
    {"CreateFileMappingA",6,NULL,"kernel32.dll",NULL,guest32_handles},
    {"MapViewOfFile",5,NULL,"kernel32.dll",NULL,guest32_handles},
    {"UnmapViewOfFile",1,NULL,"kernel32.dll",NULL,guest32_handles},
    {"DuplicateHandle",7,NULL,"kernel32.dll",NULL,guest32_handles},
    {"CreatePipe",4,NULL,"kernel32.dll",NULL,guest32_handles},
    {"PeekNamedPipe",6,NULL,"kernel32.dll",NULL,guest32_handles},
    {"SetEndOfFile",1,NULL,"kernel32.dll",NULL,guest32_handles},
    {"LockFile",5,NULL,"kernel32.dll",NULL,guest32_handles},
    {"UnlockFile",5,NULL,"kernel32.dll",NULL,guest32_handles},
    {"ReadFile",5,NULL,"kernel32.dll",NULL,guest32_handles},
    {"WriteFile",5,NULL,"kernel32.dll",NULL,guest32_handles},
    {"GetOverlappedResult",4,NULL,"kernel32.dll",NULL,guest32_handles},
    {"GetFileTime",4,NULL,"kernel32.dll",NULL,guest32_handles},
    {"SetFileTime",4,NULL,"kernel32.dll",NULL,guest32_handles},
    {"GetFileInformationByHandle",2,NULL,"kernel32.dll",NULL,guest32_handles},
    {"GetCurrentDirectoryA",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetCurrentDirectoryW",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"SetCurrentDirectoryA",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"SetCurrentDirectoryW",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetFullPathNameW",4,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetDriveTypeA",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetDriveTypeW",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetFileAttributesA",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetFileAttributesW",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"SetFileAttributesA",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"SetFileAttributesW",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetLogicalDrives",0,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetDiskFreeSpaceExA",4,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetDiskFreeSpaceExW",4,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetDiskFreeSpaceA",5,NULL,"kernel32.dll",NULL,guest32_paths},
    {"CopyFileA",3,NULL,"kernel32.dll",NULL,guest32_paths},
    {"CopyFileW",3,NULL,"kernel32.dll",NULL,guest32_paths},
    {"MoveFileA",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"MoveFileW",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"CreateDirectoryA",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"CreateDirectoryW",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"RemoveDirectoryA",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"RemoveDirectoryW",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"DeleteFileA",1,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetTempPathA",2,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetTempFileNameA",4,NULL,"kernel32.dll",NULL,guest32_paths},
    {"GetTempFileNameW",4,NULL,"kernel32.dll",NULL,guest32_paths},
    {"WritePrivateProfileStringA",4,NULL,"kernel32.dll",NULL,guest32_profile},
    {"GetStdHandle",1,NULL,"kernel32.dll",NULL,guest32_files},
    {"SetStdHandle",2,NULL,"kernel32.dll",NULL,guest32_files},
    {"FlushFileBuffers",1,NULL,"kernel32.dll",NULL,guest32_files},
    {"FindFirstFileA",2,NULL,"kernel32.dll",NULL,guest32_files},
    {"FindFirstFileW",2,NULL,"kernel32.dll",NULL,guest32_files},
    {"FindNextFileW",2,NULL,"kernel32.dll",NULL,guest32_files},
    {"FindNextFileA",2,NULL,"kernel32.dll",NULL,guest32_files},
    {"FindClose",1,NULL,"kernel32.dll",NULL,guest32_files},
    {"GetVolumeInformationA",8,NULL,"kernel32.dll",NULL,guest32_files},
    {"GetFullPathNameA",4,NULL,"kernel32.dll",NULL,guest32_files},
    {"#17",0,NULL,"comctl32.dll",NULL,guest32_common},
    {"InitCommonControls",0,NULL,"comctl32.dll",NULL,guest32_common},
    {"ImageList_Create",5,NULL,"comctl32.dll",NULL,guest32_common},
    {"ImageList_Destroy",1,NULL,"comctl32.dll",NULL,guest32_common},
    {"ImageList_GetIconSize",3,NULL,"comctl32.dll",NULL,guest32_common},
    {"OpenPrinterA",3,NULL,"winspool.drv",NULL,guest32_common},
    {"DocumentPropertiesA",6,NULL,"winspool.drv",NULL,guest32_common},
    {"ClosePrinter",1,NULL,"winspool.drv",NULL,guest32_common},
    {"RegCreateKeyExA",9,NULL,"advapi32.dll",NULL,guest32_registry},
    {"RegOpenKeyExA",5,NULL,"advapi32.dll",NULL,guest32_registry},
    {"RegSetValueExA",6,NULL,"advapi32.dll",NULL,guest32_registry},
    {"RegQueryValueExA",6,NULL,"advapi32.dll",NULL,guest32_registry},
    {"RegCloseKey",1,NULL,"advapi32.dll",NULL,guest32_registry},
    {"DragFinish",1,NULL,"shell32.dll",NULL,guest32_heap},
    {"DragQueryFileA",4,NULL,"shell32.dll",NULL,guest32_heap},
    {"FormatMessageA",7,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrlenA",1,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrcpynA",3,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrcpyA",2,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrcatA",2,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrcmpiA",2,NULL,"kernel32.dll",NULL,guest32_basic},
    {"lstrcmpA",2,NULL,"kernel32.dll",NULL,guest32_basic},
    {"MulDiv",3,NULL,"kernel32.dll",NULL,guest32_basic},
    {"GlobalAddAtomA",1,NULL,"kernel32.dll",NULL,guest32_basic},
    {"GlobalDeleteAtom",1,NULL,"kernel32.dll",NULL,guest32_basic},
    {"GlobalGetAtomNameA",3,NULL,"kernel32.dll",NULL,guest32_basic},
    {"LoadStringA",4,NULL,"user32.dll",NULL,guest32_gdi},
    {"LoadStringW",4,NULL,"user32.dll",NULL,guest32_gdi},
    {"LoadBitmapA",2,NULL,"user32.dll",NULL,guest32_gdi},
    {"LoadBitmapW",2,NULL,"user32.dll",NULL,guest32_gdi},
    {"GetSysColor",1,NULL,"user32.dll",NULL,guest32_gdi},
    {"GetSysColorBrush",1,NULL,"user32.dll",NULL,guest32_gdi},
    {"FillRect",3,NULL,"user32.dll",NULL,guest32_gdi},
    {"TabbedTextOutA",8,NULL,"user32.dll",NULL,guest32_gdi},
    {"GrayStringA",9,NULL,"user32.dll",NULL,guest32_gdi},
    USER(ScrollWindow,5),
    GDI32(CreateBitmap,5), GDI32(Escape,5),
    GDI32(SaveDC,1), GDI32(RestoreDC,2), GDI32(PtVisible,3), GDI32(RectVisible,2), GDI32(GetClipBox,2),
    GDI32(SetViewportOrgEx,4), GDI32(OffsetViewportOrgEx,4), GDI32(SetWindowExtEx,4),
    GDI32(SetViewportExtEx,4), GDI32(ScaleWindowExtEx,6), GDI32(ScaleViewportExtEx,6),
    GDI32(TranslateCharsetInfo,3), GDI32(GetOutlineTextMetricsA,3), GDI32(GetFontLanguageInfo,1),
    GDI32(GetGlyphOutlineA,7), GDI32(GetGlyphOutlineW,7),
    GDI32(GetCharacterPlacementA,6), GDI32(GetCharacterPlacementW,6),
    GDI32(TextOutA,5), GDI32(TextOutW,5), GDI32(ExtTextOutA,8), GDI32(ExtTextOutW,8),
    {"DrawTextA",5,NULL,"user32.dll",NULL,guest32_gdi},
    {"DrawTextW",5,NULL,"user32.dll",NULL,guest32_gdi},
    GDI32(CreateFontIndirectA,1), GDI32(CreateFontIndirectW,1), GDI32(GetStockObject,1),
    GDI32(GetTextMetricsA,2), GDI32(GetTextMetricsW,2), GDI32(GetTextExtentPoint32A,4),
    GDI32(GetTextExtentPoint32W,4), GDI32(SetTextColor,2), GDI32(SetBkColor,2),
    GDI32(SetBkMode,2), GDI32(SetTextAlign,2), GDI32(MoveToEx,4), GDI32(SetMapMode,2),
    GDI32(GetObjectA,3), GDI32(GetObjectW,3), GDI32(GetCurrentObject,2),
    GDI32(StretchBlt,11),
    GDI32(CreateCompatibleDC,1), GDI32(DeleteDC,1), GDI32(CreateCompatibleBitmap,3),
    GDI32(CreateDIBSection,6), GDI32(GetDIBits,7), GDI32(DeleteObject,1),
    GDI32(SelectObject,2), GDI32(GetPixel,3), GDI32(SetPixel,4), GDI32(SetStretchBltMode,2),
#undef GDI32
    SYNC32(CreateSemaphoreA,4), SYNC32(CreateSemaphoreW,4), SYNC32(ReleaseSemaphore,3),
    SYNC32(OpenSemaphoreA,3), SYNC32(OpenSemaphoreW,3),
    SYNC32(CreateEventA,4), SYNC32(CreateEventW,4), SYNC32(OpenEventA,3), SYNC32(OpenEventW,3),
    SYNC32(OpenMutexA,3), SYNC32(OpenMutexW,3),
    SYNC32(CreateMutexA,3), SYNC32(CreateMutexW,3), SYNC32(ReleaseMutex,1),
    SYNC32(WaitForSingleObjectEx,3), SYNC32(WaitForMultipleObjectsEx,5),
    SYNC32(WaitForMultipleObjects,4), DESCRIBE(ResumeThread,1)
#undef SYNC32
    ENV32(GetEnvironmentStrings,0), ENV32(GetEnvironmentStringsA,0), ENV32(GetEnvironmentStringsW,0),
    ENV32(FreeEnvironmentStringsA,1), ENV32(FreeEnvironmentStringsW,1),
    ENV32(GetEnvironmentVariableA,3), ENV32(GetEnvironmentVariableW,3),
    ENV32(SetEnvironmentVariableA,2), ENV32(SetEnvironmentVariableW,2),
#undef ENV32
    START32(GetVersion,0), START32(GetVersionExA,1), START32(GetVersionExW,1),
    START32(InterlockedIncrement,1), START32(InterlockedDecrement,1),
    START32(InterlockedExchange,2), START32(InterlockedExchangeAdd,2),
    START32(InterlockedCompareExchange,3),
    START32(CompareStringA,6), START32(CompareStringW,6),
    START32(GetACP,0), START32(GetOEMCP,0), START32(IsValidCodePage,1),
    START32(GetCPInfo,2), START32(MultiByteToWideChar,6), START32(WideCharToMultiByte,8),
    START32(GetStringTypeW,4), START32(GetStringTypeA,5),
    START32(LCMapStringW,6), START32(LCMapStringA,6),
    START32(GetWindowsDirectoryA,2), START32(GetWindowsDirectoryW,2),
    START32(GetSystemDirectoryA,2), START32(GetSystemDirectoryW,2),
    START32(GetLocaleInfoA,4), START32(GetLocaleInfoW,4),
    START32(GetUserDefaultLCID,0), START32(GetThreadLocale,0),
    START32(SetErrorMode,1), START32(GetErrorMode,0), START32(SetHandleCount,1),
#undef START32
    HEAP32(GetProcessHeap,0), HEAP32(HeapCreate,3), HEAP32(HeapDestroy,1),
    HEAP32(GlobalAlloc,2), HEAP32(GlobalFree,1), HEAP32(GlobalReAlloc,3), HEAP32(GlobalSize,1),
    HEAP32(GlobalLock,1), HEAP32(GlobalUnlock,1), HEAP32(GlobalHandle,1), HEAP32(GlobalFlags,1),
    HEAP32(LocalAlloc,2), HEAP32(LocalFree,1), HEAP32(LocalReAlloc,3), HEAP32(LocalSize,1),
    HEAP32(LocalLock,1), HEAP32(LocalUnlock,1), HEAP32(LocalHandle,1), HEAP32(LocalFlags,1),
    HEAP32(HeapAlloc,3), HEAP32(HeapReAlloc,4), HEAP32(HeapSize,3), HEAP32(HeapFree,3),
    HEAP32(HeapValidate,3), HEAP32(HeapCompact,2), HEAP32(HeapWalk,2),
#undef HEAP32
    SERVICE(kernel32,InitializeCriticalSection,1),
    SERVICE(kernel32,InitializeCriticalSectionAndSpinCount,2),
    SERVICE(kernel32,EnterCriticalSection,1), SERVICE(kernel32,TryEnterCriticalSection,1),
    SERVICE(kernel32,LeaveCriticalSection,1), SERVICE(kernel32,DeleteCriticalSection,1),
    SERVICE(kernel32,SetThreadAffinityMask,2), SERVICE(kernel32,GetProcessAffinityMask,3),
    SERVICE(kernel32,SetThreadPriority,2),
    SERVICE(ole32,CoInitialize,1), SERVICE(ole32,CoInitializeEx,2), SERVICE(ole32,CoUninitialize,0),
    SERVICE(winmm,timeBeginPeriod,1), SERVICE(winmm,timeEndPeriod,1), SERVICE(winmm,timeGetTime,0),
    SEH32(AddVectoredExceptionHandler,2), SEH32(RemoveVectoredExceptionHandler,1),
    {"RtlUnwind",4,NULL,"ntdll.dll",NULL,guest32_exception},
    SEH32(UnhandledExceptionFilter,1), SERVICE(kernel32,TerminateProcess,2),
    SEH32(RaiseException,4), SEH32(RtlUnwind,4), SEH32(SetUnhandledExceptionFilter,1),
    {"SetFilePointerEx",5,NULL,"kernel32.dll","SetFilePointerEx",NULL,STDCALL32,1u<<1},
    {"GetSystemInfo",1,NULL,"kernel32.dll",NULL,guest32_memory},
    {"ReadProcessMemory",5,NULL,"kernel32.dll",NULL,guest32_memory},
    {"IsBadReadPtr",2,NULL,"kernel32.dll",NULL,guest32_memory},
    {"IsBadWritePtr",2,NULL,"kernel32.dll",NULL,guest32_memory},
    {"IsBadCodePtr",1,NULL,"kernel32.dll",NULL,guest32_memory},
    MODULE(FindResourceA,3), MODULE(FindResourceW,3), MODULE(LoadResource,2),
    MODULE(SizeofResource,2), MODULE(LockResource,1), MODULE(FreeResource,1),
    MODULE(GetProcessVersion,1),
    {"VirtualQuery",3,NULL,"kernel32.dll",NULL,guest32_memory},
    {"VirtualAlloc",4,NULL,"kernel32.dll",NULL,guest32_memory},
    {"VirtualProtect",4,NULL,"kernel32.dll",NULL,guest32_memory},
    {"VirtualFree",3,NULL,"kernel32.dll",NULL,guest32_memory},
    {"FlushInstructionCache",3,NULL,"kernel32.dll",NULL,guest32_memory},
#define WS32(id,fn,n) {#fn,n,NULL,"ws2_32.dll",NULL,guest32_winsock},
#include "winsock32.def"
#undef WS32
    {"DirectSoundEnumerateA",2,NULL,"dsound.dll",NULL,guest32_ds_enum},
    {"DirectSoundEnumerateW",2,NULL,"dsound.dll",NULL,guest32_ds_enum},
    {"DirectSoundCreate", 3, NULL, "dsound.dll", NULL, guest32_ds},
    {"DirectSoundCreate8", 3, NULL, "dsound.dll", NULL, guest32_ds},
#include "ds32_methods.def"
#undef DS
    {"DirectInput8Create", 5, NULL, "dinput8.dll", NULL, guest32_di},
#include "di32_methods.def"
#undef DI
    MODULE(DisableThreadLibraryCalls, 1),
    MODULE(GetCommandLineA, 0), MODULE(GetCommandLineW, 0),
    MODULE(GetModuleFileNameA, 3), MODULE(GetModuleFileNameW, 3),
    MODULE(GetStartupInfoA, 1), MODULE(GetStartupInfoW, 1),
    MODULE(LoadLibraryExA, 3), MODULE(LoadLibraryExW, 3),
    MODULE(LoadLibraryA, 1), MODULE(LoadLibraryW, 1), MODULE(FreeLibrary, 1),
    MODULE(GetProcAddress, 2), MODULE(GetModuleHandleA, 1), MODULE(GetModuleHandleW, 1),
    {"Direct3DCreate9", 1, NULL, "d3d9.dll", NULL, guest32_dx},
    COM32("Unsupported.DirectInput8", 1), COM32("Unsupported.DirectInputDevice8", 1),
    COM32("Unsupported.DirectSound8", 1), COM32("Unsupported.DirectSoundBuffer8", 1),
    COM32("QueryInterface", 3), COM32("Unsupported", 1), COM32("AddRef", 1), COM32("Release", 1),
#include "dx32_methods.def"
#undef METHOD
    WAVE(waveOutPause,1), WAVE(waveOutRestart,1), WAVE(waveOutReset,1),
    WAVE(waveOutSetVolume,2), WAVE(waveOutGetVolume,2),
    WAVE(waveOutOpen, 6), WAVE(waveOutClose, 1), WAVE(waveOutWrite, 3),
    WAVE(waveOutPrepareHeader, 3), WAVE(waveOutUnprepareHeader, 3),
    {"MessageBoxA",4,NULL,"user32.dll",NULL,guest32_startup},
    USER(GetClassLongA,2), USER(GetClassLongW,2), USER(GetWindowLongA,2), USER(GetWindowLongW,2),
    USER(GetWindowThreadProcessId,2), USER(GetTopWindow,1), USER(GetWindow,2),
    USER(IsIconic,1), USER(GetActiveWindow,0), USER(GetCursorPos,1), USER(ShowCursor,1),
    USER(MoveWindow,6), USER(WaitMessage,0),
    USER(ClipCursor,1), USER(GetClipCursor,1), USER(SetCursorPos,2),
    USER(SetCursor,1), USER(UnregisterClassA,2), USER(UnregisterClassW,2),
    USER(ChangeDisplaySettingsA,2), USER(ChangeDisplaySettingsW,2),
    USER(BeginPaint,2), USER(EndPaint,2),
    USER(ShowWindow,2), USER(DestroyWindow,1), USER(IsWindow,1), USER(IsWindowVisible,1),
    USER(AdjustWindowRectEx,4), USER(AdjustWindowRect,3), USER(GetMenuCheckMarkDimensions,0),
    USER(SystemParametersInfoA,4), USER(SystemParametersInfoW,4),
    USER(WinHelpA,4),
    USER(GetMonitorInfoA,2), USER(GetMonitorInfoW,2),
    USER(MonitorFromWindow,2), USER(EnumDisplaySettingsA,3), USER(SendDlgItemMessageA,5),
    USER(DialogBoxParamA,5), USER(DialogBoxParamW,5), USER(GetDlgItem,2), USER(GetDlgCtrlID,1),
    USER(GetNextDlgTabItem,3), USER(EndDialog,2), USER(ShowOwnedPopups,2),
    USER(GetDesktopWindow,0), USER(GetLastActivePopup,1), USER(GetParent,1), USER(IsChild,2),
    USER(GetForegroundWindow,0), USER(SetForegroundWindow,1), USER(BringWindowToTop,1),
    USER(SetActiveWindow,1), USER(SetFocus,1), USER(GetFocus,0),
    USER(SetCapture,1), USER(ReleaseCapture,0), USER(GetCapture,0),
    USER(BeginDeferWindowPos,1), USER(DeferWindowPos,8), USER(EndDeferWindowPos,1),
    USER(SetPropA,3), USER(GetPropA,2), USER(RemovePropA,2),
    USER(SetPropW,3), USER(GetPropW,2), USER(RemovePropW,2),
    USER(RegisterWindowMessageA,1), USER(RegisterWindowMessageW,1),
    USER(GetClassInfoExA,3), USER(GetClassInfoExW,3),
    USER(FindWindowA,2), USER(FindWindowW,2), USER(GetClassInfoA,3), USER(GetClassInfoW,3),
    USER(SetScrollInfo,4), USER(GetScrollInfo,3), USER(SetScrollRange,5), USER(GetScrollRange,4),
    USER(SetScrollPos,4), USER(GetScrollPos,2), USER(ShowScrollBar,3),
    USER(SetWindowsHookExA,4), USER(SetWindowsHookExW,4), USER(UnhookWindowsHookEx,1), USER(CallNextHookEx,4),
    USER(PackDDElParam,3), USER(UnpackDDElParam,4), USER(ReuseDDElParam,5), USER(FreeDDElParam,2),
    USER(GetMessageA,4), USER(GetMessageW,4), USER(GetMessageTime,0), USER(GetMessagePos,0),
    USER(GetKeyboardState,1), USER(GetAsyncKeyState,1),
    USER(GetKeyState,1), USER(InvalidateRect,3), USER(ValidateRect,2), USER(UpdateWindow,1),
    USER(MapVirtualKeyA,2), USER(MapVirtualKeyW,2), USER(MapVirtualKeyExA,3), USER(MapVirtualKeyExW,3),
    USER(ToAsciiEx,6), USER(ToAscii,5), USER(GetKeyboardLayout,1),
    USER(wvsprintfA,3),
    {"wsprintfA",2,NULL,"user32.dll",NULL,user32_guest,CDECL32},
    USER(CharUpperA,1),
    USER(LoadCursorA,2), USER(LoadCursorW,2), USER(GetCursor,0), USER(LoadIconA,2), USER(LoadIconW,2),
    USER(SetMenuItemBitmaps,5), USER(GetMenuItemInfoA,4), USER(GetMenuItemInfoW,4),
    USER(LoadMenuA,2), USER(LoadMenuW,2), USER(LoadAcceleratorsA,2), USER(LoadAcceleratorsW,2),
    USER(TranslateAcceleratorA,3), USER(TranslateAcceleratorW,3),
    USER(CreateMenu,0), USER(CreatePopupMenu,0), USER(AppendMenuA,4), USER(AppendMenuW,4),
    USER(ModifyMenuA,5), USER(ModifyMenuW,5), USER(GetMenuStringA,5), USER(GetMenuStringW,5),
    USER(GetMenuItemCount,1), USER(GetMenuItemID,2), USER(GetSubMenu,2), USER(GetMenuState,3),
    USER(CheckMenuItem,3), USER(EnableMenuItem,3), USER(IsMenu,1), USER(DestroyMenu,1),
    USER(GetMenu,1), USER(SetMenu,2),
    USER(GetClassNameA,3), USER(GetClassNameW,3), USER(GetWindowTextA,3), USER(GetWindowTextW,3),
    USER(SetWindowTextA,2), USER(EnableWindow,2), USER(IsWindowEnabled,1),
    USER(SetWindowLongA,3), USER(SetWindowLongW,3), USER(CallWindowProcA,5), USER(CallWindowProcW,5),
    USER(MapWindowPoints,4), USER(CopyRect,2), USER(SetRectEmpty,1), USER(EqualRect,2),
    USER(PtInRect,3), USER(SetWindowPos,7), USER(WindowFromPoint,2),
    USER(GetSystemMetrics,1), USER(ClientToScreen,2), USER(ScreenToClient,2),
    USER(GetDC,1), USER(ReleaseDC,2),
    {"GetPixelFormat",1,NULL,"gdi32.dll",NULL,user32_guest},
    {"SetPixelFormat",3,NULL,"gdi32.dll",NULL,user32_guest},
    {"ChoosePixelFormat",2,NULL,"gdi32.dll",NULL,user32_guest},
    {"DescribePixelFormat",4,NULL,"gdi32.dll",NULL,user32_guest},
    {"GetDeviceCaps",2,NULL,"gdi32.dll",NULL,user32_guest},
    USER(RegisterClassA, 1), USER(RegisterClassExA, 1), USER(RegisterClassExW, 1),
    USER(CreateWindowExA, 12), USER(DefWindowProcA, 4), USER(PeekMessageA, 5),
    USER(DispatchMessageA, 1), USER(GetClientRect, 2), USER(GetWindowRect, 2),
    USER(SendMessageA, 4), USER(SendMessageW, 4), USER(PostMessageA, 4), USER(PostMessageW, 4),
    USER(RegisterClassW, 1), USER(CreateWindowExW, 12), USER(SetWindowTextW, 2),
    USER(PeekMessageW, 5), USER(TranslateMessage, 1), USER(DispatchMessageW, 1),
    USER(PostQuitMessage, 1), USER(DefWindowProcW, 4),
    {"ExpandEnvironmentStringsA",3,NULL,"kernel32.dll",NULL,guest32_environment},
    {"RegOpenKeyA",3,NULL,"advapi32.dll",NULL,guest32_registry},
    IMPORTS(DESCRIBE)
    {"GetSystemTimeAsFileTime", 1, NULL, "kernel32.dll", "GetSystemTimePreciseAsFileTime", NULL},
    {"GetTickCount", 0, NULL, "kernel32.dll", "GetTickCount64", NULL},
    {"XInputGetState", 2, NULL, "xinput1_4.dll", "XInputGetState", NULL},
};
#define COUNT (sizeof api / sizeof api[0])
