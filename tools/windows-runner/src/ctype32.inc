// PE32 C runtime text initialization. Use system ICU on Android 12+ and
// Windows. The Windows fixture toolchain ships its import lib without ICU headers.
#ifdef _WIN32
#define PROPERTY(n) extern int8_t u_##n(int32_t)
PROPERTY(isalpha); PROPERTY(islower); PROPERTY(isupper); PROPERTY(isdigit);
PROPERTY(isspace); PROPERTY(ispunct); PROPERTY(iscntrl); PROPERTY(isblank);
PROPERTY(isxdigit); PROPERTY(isdefined);
#undef PROPERTY
extern int32_t u_toupper(int32_t);
extern int32_t u_tolower(int32_t);
#else
#include <unicode/uchar.h>
#endif

static uint16_t type1_flags(uint16_t c)
{
    uint16_t flags=0;
    if (u_isupper(c)) flags|=1;
    if (u_islower(c)) flags|=2;
    if (u_isdigit(c)) flags|=4;
    if (u_isspace(c)) flags|=8;
    if (u_ispunct(c) || (c<128 && c>32 && c!=127 && !u_isalpha(c) && !u_isdigit(c)))
        flags|=16;
    if (u_iscntrl(c)) flags|=32;
    if (u_isblank(c)) flags|=64;
    if (u_isxdigit(c)) flags|=128;
    if (u_isalpha(c)) flags|=256;
    if (u_isdefined(c)) flags|=512;
    return flags;
}

static uint32_t map_text32(const char *name,const uint32_t *a)
{
    int classify=name[0]=='G';
    int wide=name[strlen(name)-1]=='W';
    // Only GetStringTypeW omits the leading LCID argument.
    if (!classify || !wide) ++a;
    uint32_t flags=a[0];
    int32_t n=a[2],cap=classify ? 0 : (int32_t)a[4];
    if (!a[1] || n<-1 || !n || cap<0 || ((classify || cap) && !a[3]))
        return text_error(87);
    if (classify) {
        if (flags!=1) return text_error(1004); // CT_CTYPE1
    } else if (flags!=0x100 && flags!=0x200) return text_error(1004);
    const uint16_t *src=(void *)(uintptr_t)a[1];
    uint16_t *dst=(void *)(uintptr_t)a[3],*temp=NULL;
    if (wide) {
        if (n==-1) { n=0; while (src[n++]) {} }
    } else {
        const uint8_t *bytes=(void *)src;
        if (n==-1) n=strlen((const char *)bytes)+1;
        temp=malloc((size_t)n*sizeof *temp);
        if (!temp) return text_error(8);
        n=decode_bytes(bytes,n,temp,n,1,0);
        src=temp;
    }
    uint32_t result=1;
    if (classify) {
        for (int32_t i=0;i<n;i++) dst[i]=type1_flags(src[i]);
    } else if (wide && cap<n) {
        result=cap ? text_error(122) : (uint32_t)n;
    } else {
        // Simple case mapping preserves the number of UTF-16 units.
        // Recompute the byte count for ANSI, including in-place conversions.
        uint16_t *mapped=wide ? dst : temp;
        for (int32_t i=0;i<n;i++) {
            int32_t c=flags==0x100 ? u_tolower(src[i]) : u_toupper(src[i]);
            mapped[i]=c<=65535 ? (uint16_t)c : src[i];
        }
        result=wide ? (uint32_t)n : encode_units(mapped,n,(uint8_t *)dst,cap,1,0,0,NULL);
    }
    free(temp);
    return result;
}
