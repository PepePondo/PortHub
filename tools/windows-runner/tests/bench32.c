#include <windows.h>
void start(void)
{
    LARGE_INTEGER start, end, frequency;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&start)) ExitProcess(3);
    DWORD x=12345;
    for (unsigned i=0;i<5000000;i++) {
        x ^= x<<13;
        x ^= x>>17;
        x ^= x<<5;
    }
    if (!QueryPerformanceCounter(&end) || end.QuadPart<=start.QuadPart) ExitProcess(4);
    DWORD elapsed=(DWORD)((end.QuadPart-start.QuadPart)*1000000.0/frequency.QuadPart);
    if (x!=565410169u) ExitProcess(1);
    static char line[]="i386 5000000 rounds 0000000000 us\r\n";
    for (int i=sizeof line-7;i>= (int)sizeof line-16;i--) {
        line[i]='0'+elapsed%10;
        elapsed/=10;
    }
    DWORD n;
    if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),line,sizeof line-1,&n,NULL)) ExitProcess(2);
    ExitProcess(0);
}
