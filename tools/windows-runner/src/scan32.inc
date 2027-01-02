// Decode common narrow CRT input formats. All output addresses come from
// the guest's stack. Do not forward a guest varargs list to the host libc.
#include <ctype.h>
static int scan32(const char *s,const char *fmt,const uint32_t *args,size_t count)
{
    int matched=0;
    while (*fmt) {
        if (isspace((unsigned char)*fmt)) {
            while (isspace((unsigned char)*s)) s++;
            fmt++; continue;
        }
        if (!*s) return matched ? matched : -1;
        if (*fmt!='%' || fmt[1]=='%') {
            if (*fmt=='%') fmt++;
            if (*fmt++!=*s++) break;
            continue;
        }
        fmt++;
        int skip=*fmt=='*';
        if (skip) fmt++;
        unsigned width=0;
        while (*fmt>='0' && *fmt<='9') {
            width=width*10+*fmt++-'0';
            if (width>65535) return matched;
        }
        int small=*fmt=='h',large=*fmt=='l';
        if (small || large) fmt++;
        if (!*fmt || (!skip && !count)) break;
        char c=*fmt++;
        if (c!='c') while (isspace((unsigned char)*s)) s++;
        if (!*s) return matched ? matched : -1;
        void *out=NULL;
        if (!skip) {
            out=(void *)(uintptr_t)*args++;
            if (!out) break;
            count--;
        }
        if (c=='s' || c=='c') {
            if (large || (c=='s' && !width)) break;
            if (!width) width=1;
            unsigned n=0;
            while (n<width && s[n] && (c=='c' || !isspace((unsigned char)s[n]))) n++;
            if (!n || (c=='c' && n!=width)) break;
            if (out) {
                memcpy(out,s,n);
                if (c=='s') ((char *)out)[n]=0;
            }
            s+=n;
        } else {
            char input[256],*end;
            if (width>=sizeof input) break;
            size_t n=strnlen(s,width ? width : sizeof input-1);
            memcpy(input,s,n);
            input[n]=0;
            if (strchr("difFeEgGuxXo",c)==NULL) break;
            if (strchr("fFeEgG",c)) {
                double value=strtod(input,&end);
                if (end==input) break;
                float f=value;
                if (out) memcpy(out,large ? (void *)&value : (void *)&f,large ? 8 : 4);
            } else {
                unsigned base=c=='i' ? 0 : c=='o' ? 8 : (c=='x' || c=='X') ? 16 : 10;
                uint32_t value=strtoull(input,&end,base);
                if (end==input) break;
                if (out) memcpy(out,&value,small ? 2 : 4);
            }
            s+=end-input;
        }
        matched+=!skip;
    }
    return matched;
}

static uint32_t print32(char *dst,unsigned cap,const char *fmt,const uint32_t *args,size_t count)
{
    char buf[1024];
    if (!fmt || (!dst && cap)) return UINT32_MAX;
    unsigned n=format32(buf,fmt,args,count);
    if (!n && *fmt) return UINT32_MAX;
    if (cap) memcpy(dst,buf,n<cap ? n+1 : cap);
    return n>cap ? UINT32_MAX : n;
}
