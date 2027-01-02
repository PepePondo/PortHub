#include <windows.h>
#include <stdint.h>
#ifdef HOST_TEST
extern uint32_t guest32_calendar(const char *,const uint32_t *);
void set_last_error(uint32_t e) { SetLastError(e); }
#define P(p) ((uintptr_t)(p))
#define C(fn,...) guest32_calendar(#fn,(uint32_t[]){__VA_ARGS__})
int main(void)
#else
#define P(p) (p)
#define C(fn,...) fn(__VA_ARGS__)
void start(void)
#endif
{
    SYSTEMTIME s={1601,1,0,1,0,0,0,0},out;
    FILETIME f,l,t;
    if (!C(SystemTimeToFileTime,P(&s),P(&f)) || f.dwLowDateTime || f.dwHighDateTime) ExitProcess(1);
    s.wYear=2000; s.wMonth=2; s.wDay=29; s.wHour=15; s.wMilliseconds=42;
    if (!C(SystemTimeToFileTime,P(&s),P(&f)) || !C(FileTimeToSystemTime,P(&f),P(&out)) ||
        out.wDayOfWeek!=2 || out.wMilliseconds!=42 || out.wDay!=29) ExitProcess(2);
    if (!C(FileTimeToLocalFileTime,P(&f),P(&l)) || !C(LocalFileTimeToFileTime,P(&l),P(&t)) ||
        f.dwHighDateTime!=t.dwHighDateTime || f.dwLowDateTime!=t.dwLowDateTime) ExitProcess(3);
    char buf[32];
    if (C(GetDateFormatA,0x409,0,P(&s),P("yyyy-MM-dd"),P(buf),32)!=11 || buf[9]!='9') ExitProcess(4);
    if (C(GetTimeFormatA,0x409,0,P(&s),P("h:mm tt"),P(buf),32)!=8 || buf[0]!='3' || buf[5]!='P') ExitProcess(5);
    WORD d,h;
    s.wSecond=13;
    if (!C(SystemTimeToFileTime,P(&s),P(&f)) ||
        !C(FileTimeToDosDateTime,P(&f),P(&d),P(&h)) ||
        d!=((20<<9)|(2<<5)|29) || h!=((15<<11)|7) ||
        !C(DosDateTimeToFileTime,d,h,P(&l)) || !C(FileTimeToSystemTime,P(&l),P(&out)) ||
        out.wSecond!=14 || out.wMilliseconds || out.wDay!=29 || out.wYear!=2000) ExitProcess(7);
    s.wYear=1900;
    if (C(SystemTimeToFileTime,P(&s),P(&f))) ExitProcess(6);
    ExitProcess(0);
}
