// Keep ACP and OEMCP consistent with the existing UTF-8 path shims.
// Older games can also explicitly request Windows-1252.
static const uint16_t western[32]={
    0x20ac,0x81,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
    0x2c6,0x2030,0x160,0x2039,0x152,0x8d,0x17d,0x8f,
    0x90,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
    0x2dc,0x2122,0x161,0x203a,0x153,0x9d,0x17e,0x178
};

static uint32_t text_error(uint32_t code)
{
    set_last_error(code);
    return 0;
}

static int utf8_page(uint32_t page)
{
    return page==0 || page==1 || page==3 || page==65001;
}

static uint32_t decode_bytes(const uint8_t *src,size_t len,uint16_t *out,size_t cap,
                             int utf8,int strict)
{
    size_t count=0;
    for (size_t i=0;i<len;) {
        uint32_t c=src[i++];
        if (!utf8) {
            if (c>=128 && c<160) c=western[c-128];
        } else if (c>=128) {
            unsigned need=c<194 || c>244 ? 0 : c<224 ? 1 : c<240 ? 2 : 3;
            unsigned lo=c==224 ? 160 : c==240 ? 144 : 128;
            unsigned hi=c==237 ? 159 : c==244 ? 143 : 191;
            int valid=need!=0;
            c&=63>>need;
            while (need--) {
                if (i==len || src[i]<lo || src[i]>hi) { valid=0; break; }
                c=(c<<6)|(src[i++]&63);
                lo=128; hi=191;
            }
            if (!valid) {
                if (strict) return text_error(1113);
                c=0xfffd;
            }
        }
        if (c>=0x10000) {
            c-=0x10000;
            if (count<cap) out[count]=0xd800+(c>>10);
            ++count;
            c=0xdc00+(c&1023);
        }
        if (count<cap) out[count]=c;
        ++count;
    }
    return cap && count>cap ? text_error(122) : count;
}

static uint32_t encode_units(const uint16_t *src,size_t len,uint8_t *out,size_t cap,
                             int utf8,int strict,uint8_t fallback,uint32_t *used)
{
    size_t count=0;
    uint32_t replaced=0;
    for (size_t i=0;i<len;) {
        uint32_t c=src[i++];
        if (c>=0xd800 && c<=0xdfff) {
            if (c<0xdc00 && i<len && src[i]>=0xdc00 && src[i]<=0xdfff)
                c=0x10000+((c-0xd800)<<10)+(src[i++]-0xdc00);
            else if (strict) return text_error(1113);
            else c=0xfffd;
        }
        if (!utf8) {
            if (c>255 || (c>=128 && c<160)) {
                unsigned j=0;
                while (j<32 && western[j]!=c) ++j;
                if (j==32) { c=fallback; replaced=1; }
                else c=j+128;
            }
            if (count<cap) out[count]=c;
            ++count;
        } else {
            unsigned n=c<128 ? 1 : c<2048 ? 2 : c<65536 ? 3 : 4;
            if (count+n<=cap) {
                for (unsigned j=n-1;j;j--) {
                    out[count+j]=128|(c&63);
                    c>>=6;
                }
                out[count]=c|(n==1 ? 0 : n==2 ? 192 : n==3 ? 224 : 240);
            }
            count+=n;
        }
        if (count>INT32_MAX) return text_error(122);
    }
    if (used) *used=replaced;
    return cap && count>cap ? text_error(122) : count;
}

static uint32_t convert32(const uint32_t *a,int wide_input)
{
    int utf8=utf8_page(a[0]);
    int32_t len=a[3],cap=a[5];
    if ((!utf8 && a[0]!=1252) || !a[2] || len<-1 || !len || cap<0 ||
        (cap && (!a[4] || a[2]==a[4]))) return text_error(87);
    if (wide_input) {
        if (a[0]==65001 && (a[6] || a[7])) return text_error(87);
        if (a[1]&~(utf8 ? 0x80u : 0x400u)) return text_error(1004);
        const uint16_t *src=(void *)(uintptr_t)a[2];
        if (len==-1) { len=0; while (src[len++]) {} }
        return encode_units(src,len,(void *)(uintptr_t)a[4],cap,utf8,a[1]&128,
            a[6] ? *(uint8_t *)(uintptr_t)a[6] : '?',(void *)(uintptr_t)a[7]);
    }
    if (a[1]&~(utf8 ? 8u : 9u)) return text_error(1004);
    const char *src=(void *)(uintptr_t)a[2];
    if (len==-1) len=strlen(src)+1;
    return decode_bytes((const uint8_t *)src,len,(void *)(uintptr_t)a[4],cap,utf8,a[1]&8);
}
