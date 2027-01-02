// FILETIME counts 100 ns ticks since 1601. Keep the integer calendar
// independent of host time_t so pre-1970 timestamps also round-trip.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
extern void set_last_error(uint32_t);
#define DAY_TICKS 864000000000ULL
#define EPOCH_TICKS 116444736000000000ULL
typedef struct { uint16_t year,month,weekday,day,hour,minute,second,ms; } system32;

static unsigned year_days(unsigned y)
{
    unsigned t=y-1;
    return t*365+t/4-t/100+t/400-584388;
}

static unsigned month_days(unsigned y,unsigned m)
{
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m-1]+(m==2 && year_days(y+1)-year_days(y)==366);
}

static int to_ticks(const system32 *s,uint64_t *out)
{
    if (s->year<1601 || s->year>30828 || !s->month || s->month>12 || !s->day ||
        s->day>month_days(s->year,s->month) || s->hour>23 || s->minute>59 ||
        s->second>59 || s->ms>999) return 0;
    unsigned days=year_days(s->year)+s->day-1;
    for (unsigned i=1;i<s->month;i++) days+=month_days(s->year,i);
    *out=days*DAY_TICKS+(s->hour*3600+s->minute*60+s->second)*10000000ULL+s->ms*10000ULL;
    return *out<=INT64_MAX;
}

static int from_ticks(uint64_t ticks,system32 *s)
{
    if (ticks>INT64_MAX) return 0;
    unsigned days=ticks/DAY_TICKS,lo=1601,hi=30829;
    while (hi-lo>1) {
        unsigned mid=(lo+hi)/2;
        if (year_days(mid)<=days) lo=mid;
        else hi=mid;
    }
    unsigned d=days-year_days(lo),m=1;
    while (d>=month_days(lo,m)) { d-=month_days(lo,m); m++; }
    unsigned ms=ticks%DAY_TICKS/10000;
    *s=(system32){lo,m,(days+1)%7,d+1,ms/3600000,ms/60000%60,ms/1000%60,ms%1000};
    return 1;
}

static int64_t bias32(void)
{
    time_t now=time(NULL);
    struct tm local;
#ifdef _WIN32
    localtime_s(&local,&now);
#else
    localtime_r(&now,&local);
#endif
    system32 s={local.tm_year+1900,local.tm_mon+1,0,local.tm_mday,local.tm_hour,local.tm_min,local.tm_sec,0};
    uint64_t wall;
    if (!to_ticks(&s,&wall)) return 0;
    return (int64_t)(EPOCH_TICKS+now*10000000ULL-wall);
}

static system32 local32(void)
{
    struct timespec t;
    timespec_get(&t,TIME_UTC);
    system32 s={0};
    from_ticks(EPOCH_TICKS+t.tv_sec*10000000ULL+t.tv_nsec/100-bias32(),&s);
    return s;
}

static uint32_t format_date32(const uint32_t *a,int date)
{
    system32 s=a[2] ? *(system32 *)(uintptr_t)a[2] : local32();
    if (date) s.hour=s.minute=s.second=s.ms=0;
    else { s.year=2000; s.month=s.day=1; }
    uint64_t ticks;
    if (!to_ticks(&s,&ticks)) { set_last_error(87); return 0; }
    from_ticks(ticks,&s);
    const char *fmt=(void *)(uintptr_t)a[3];
    if (!fmt) {
        if (date) fmt=a[1]&2 ? "dddd, MMMM d, yyyy" : a[1]&8 ? "MMMM yyyy" : "M/d/yyyy";
        else if (a[1]&8) fmt=a[1]&1 ? "HH" : a[1]&2 ? "HH:mm" : "HH:mm:ss";
        else if (a[1]&4) fmt=a[1]&1 ? "h" : a[1]&2 ? "h:mm" : "h:mm:ss";
        else fmt=a[1]&1 ? "h tt" : a[1]&2 ? "h:mm tt" : "h:mm:ss tt";
    }
    static const char *months[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
    static const char *days[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    char buf[1024];
    unsigned n=0,quote=0;
    while (*fmt) {
        char c=*fmt++;
        if (c=='\'' && *fmt!='\'') { quote=!quote; continue; }
        if (c=='\'') fmt++;
        if (n+16>=sizeof buf) { set_last_error(122); return 0; }
        if (quote || !strchr(date ? "yMd" : "hHmst",c)) { buf[n++]=c; continue; }
        unsigned count=1;
        while (*fmt==c) { fmt++; count++; }
        if (c=='t') n+=snprintf(buf+n,16,"%.*s",count==1 ? 1 : 2,s.hour<12 ? "AM" : "PM");
        else if ((c=='M' || c=='d') && count>2)
            n+=snprintf(buf+n,16,"%.*s",count==3 ? 3 : 12,c=='M' ? months[s.month-1] : days[s.weekday]);
        else {
            unsigned v=c=='y' ? (count<=2 ? s.year%100 : s.year) : c=='M' ? s.month :
                c=='d' ? s.day : c=='H' ? s.hour : c=='h' ? (s.hour+11)%12+1 : c=='m' ? s.minute : s.second;
            n+=snprintf(buf+n,16,"%0*u",count==1 ? 1 : c=='y' && count>2 ? 4 : 2,v);
        }
    }
    buf[n++]=0;
    if (a[5]) {
        if (!a[4] || (int32_t)a[5]<(int)n) { set_last_error(122); return 0; }
        memcpy((void *)(uintptr_t)a[4],buf,n);
    }
    return n;
}

uint32_t guest32_calendar(const char *op,const uint32_t *a)
{
    if (!strcmp(op,"GetTimeFormatA")) return format_date32(a,0);
    if (!strcmp(op,"GetDateFormatA")) return format_date32(a,1);
    void *src=(void *)(uintptr_t)a[0];
    if (!strcmp(op,"GetLocalTime")) { if (src) *(system32 *)src=local32(); return 0; }
    if (!strcmp(op,"GetTimeZoneInformation")) {
        if (!src) { set_last_error(87); return UINT32_MAX; }
        memset(src,0,172);
        *(int32_t *)src=bias32()/600000000;
        return 0; // current fixed offset, no transition rules
    }
    void *dst=(void *)(uintptr_t)a[1];
    uint64_t ticks;
    if (!strcmp(op,"DosDateTimeToFileTime")) {
        uint16_t d=a[0],t=a[1];
        system32 s={1980+(d>>9),(d>>5)&15,0,d&31,t>>11,(t>>5)&63,(t&31)*2,0};
        if (a[2] && to_ticks(&s,&ticks)) {
            memcpy((void *)(uintptr_t)a[2],&ticks,8);
            return 1;
        }
        set_last_error(87);
        return 0;
    }
    if (src && dst) {
        if (!strcmp(op,"SystemTimeToFileTime")) {
            if (to_ticks(src,&ticks)) { memcpy(dst,&ticks,8); return 1; }
        } else {
            memcpy(&ticks,src,8);
            if (!strcmp(op,"FileTimeToDosDateTime")) {
                system32 s;
                // Windows rounds any fractional DOS interval up, including
                // the last interval before a date change.
                if (ticks>INT64_MAX) { set_last_error(87); return 0; }
                ticks=(ticks+19999999ULL)/20000000ULL*20000000ULL;
                if (a[2] && from_ticks(ticks,&s) && s.year>=1980 && s.year<=2107) {
                    uint16_t date=((s.year-1980)<<9)|(s.month<<5)|s.day;
                    uint16_t time=(s.hour<<11)|(s.minute<<5)|(s.second/2);
                    memcpy(dst,&date,2);
                    memcpy((void *)(uintptr_t)a[2],&time,2);
                    return 1;
                }
            } else if (!strcmp(op,"FileTimeToSystemTime")) {
                if (from_ticks(ticks,dst)) return 1;
            } else if (ticks<=INT64_MAX) {
                ticks+=*op=='L' ? bias32() : -bias32();
                if (ticks<=INT64_MAX) { memcpy(dst,&ticks,8); return 1; }
            }
        }
    }
    set_last_error(87);
    return 0;
}
