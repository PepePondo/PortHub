// wsprintfA is cdecl. The guest owns the argument list and the output
// buffer (documented maximum 1024 bytes). Never pass guest format strings
// or guest varargs to a native printf implementation.
static uint32_t format32(char *out,const char *fmt,const uint32_t *args,size_t available)
{
    if (!out || !fmt) return 0;
    unsigned used=0;
    while (*fmt && used<1023) {
        if (*fmt!='%') { out[used++]=*fmt++; continue; }
        fmt++;
        if (*fmt=='%') { out[used++]='%'; fmt++; continue; }
        int left=0,zero=0,alternate=0;
        while (*fmt=='-' || *fmt=='0' || *fmt=='#') {
            left|=*fmt=='-'; zero|=*fmt=='0'; alternate|=*fmt=='#'; fmt++;
        }
        unsigned width=0,precision=1023;
        while (*fmt>='0' && *fmt<='9') {
            width=width*10+(*fmt++-'0');
            if (width>1023) goto bad;
        }
        if (*fmt=='.') {
            fmt++; precision=0;
            while (*fmt>='0' && *fmt<='9') {
                precision=precision*10+(*fmt++-'0');
                if (precision>1023) goto bad;
            }
        }
        int wide=*fmt=='l' || *fmt=='w',small=*fmt=='h';
        if (wide || small) fmt++;
        if (!*fmt || !available) goto bad;
        char spec=*fmt++,temp[1024],prefix[2];
        unsigned len=0,pre=0;
        uint32_t v;
        memcpy(&v,args++,4);
        available--;
        if (spec=='s' || spec=='S') {
            if (!v) goto bad;
            if (wide || (spec=='S' && !small)) {
                const uint16_t *p=(void *)(uintptr_t)v;
                while (len<precision && p[len]) {
                    temp[len]=p[len]<=255 ? (char)p[len] : '?';
                    len++;
                }
            } else {
                const char *p=(void *)(uintptr_t)v;
                while (len<precision && p[len]) { temp[len]=p[len]; len++; }
            }
            zero=0;
        } else if (spec=='c' || spec=='C') {
            temp[len++]=(char)v;
            zero=0;
        } else {
            unsigned base=10;
            if (spec=='x' || spec=='X' || spec=='p') {
                base=16;
                if (alternate) { prefix[pre++]='0'; prefix[pre++]=spec; }
                if (spec=='p') { width=8; zero=1; }
            } else if (spec!='d' && spec!='i' && spec!='u') goto bad;
            int sign=spec=='d' || spec=='i';
            if (small) v=sign ? (uint32_t)(int16_t)v : (uint16_t)v;
            if (sign && (int32_t)v<0) { prefix[pre++]='-'; v=0u-v; }
            const char *digits=spec=='x' ? "0123456789abcdef" : "0123456789ABCDEF";
            do { temp[len++]=digits[v%base]; v/=base; } while (v);
            if (precision!=1023) while (len<precision) temp[len++]='0';
            for (unsigned i=0;i<len/2;i++) {
                char c=temp[i]; temp[i]=temp[len-i-1]; temp[len-i-1]=c;
            }
        }
        unsigned pad=width>len+pre ? width-len-pre : 0;
        if (len+pre+pad>1023-used) goto bad;
        if (!left && !zero) { memset(out+used,' ',pad); used+=pad; }
        memcpy(out+used,prefix,pre); used+=pre;
        if (!left && zero) { memset(out+used,'0',pad); used+=pad; }
        memcpy(out+used,temp,len); used+=len;
        if (left) { memset(out+used,' ',pad); used+=pad; }
    }
    out[used]=0;
    return used;
bad:
    out[0]=0;
    return 0;
}

static uint32_t upper32(uint32_t v)
{
    uint8_t single=(uint8_t)v;
    uint8_t *s=v<65536 ? &single : (void *)(uintptr_t)v;
    while (*s) {
        if ((*s>='a' && *s<='z') || (*s>=224 && *s<=254 && *s!=247)) *s-=32;
        else if (*s==255) *s=159;
        else if (*s==154 || *s==156 || *s==158) *s-=16;
        if (v<65536) break;
        s++;
    }
    return v<65536 ? single : v;
}
