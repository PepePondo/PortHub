// No CRT startup, TLS or runtime DLLs. Run the same file on Windows and in the runner.
#include <windows.h>

void start(void)
{
    static const char line[] = "PortHub i386 OK\r\n";
    DWORD count = 0;
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    BOOL ok = WriteFile(output, line, sizeof line - 1, &count, NULL);
    ExitProcess(ok && count == sizeof line - 1 ? 0 : 1);
}
