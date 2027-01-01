// The PE32 process uses the same US English locale and Windows paths as
// the x64 runtime. Paths describe the guest namespace, never host paths.
static uint32_t copy_setting(const char *value,uint32_t address,uint32_t cap,int wide,int path)
{
    size_t n=strlen(value)+1;
    if (!cap || (path && cap<n)) return n;
    if (!address) return text_error(87);
    if (cap<n) return text_error(122);
    if (wide) {
        uint16_t *out=(void *)(uintptr_t)address;
        for (size_t i=0;i<n;i++) out[i]=(uint8_t)value[i];
    } else memcpy((void *)(uintptr_t)address,value,n);
    return n-path;
}

static uint32_t locale_info32(const uint32_t *a,int wide)
{
    // LCID 0x409, system/user default, or neutral.
    if (a[0] && a[0]!=0x409 && a[0]!=0x400 && a[0]!=0x800)
        return text_error(87);
    if ((int32_t)a[3]<0) return text_error(87);
    static const struct { unsigned id; const char *text; int numeric; } values[]={
        {1,"0409",1},{2,"English (United States)",0},{3,"ENU",0},
        {4,"English",0},{5,"1",1},{6,"United States",0},{7,"USA",0},
        {8,"United States",0},{9,"0409",1},{10,"1",1},{11,"65001",1},
        {12,",",0},{13,"0",1},{14,".",0},{15,",",0},{16,"3;0",0},{17,"2",1},
        {18,"1",1},{19,"0123456789",0},{20,"$",0},{21,"USD",0},{22,".",0},
        {23,",",0},{24,"3;0",0},{25,"2",1},{26,"2",1},{27,"0",1},{28,"0",1},
        {29,"/",0},{30,":",0},{31,"M/d/yyyy",0},{32,"dddd, MMMM d, yyyy",0},
        {40,"AM",0},{41,"PM",0},{0x50,"",0},{0x51,"-",0},
        {0x59,"en",0},{0x5a,"US",0},{0x5c,"en-US",0},
        {0x1001,"English",0},{0x1002,"United States",0},
        {0x1003,"h:mm:ss tt",0},{0x1004,"65001",1}
    };
    unsigned id=a[1]&0x0fffffff;
    for (size_t i=0;i<sizeof values/sizeof values[0];i++) {
        if (values[i].id!=id) continue;
        if (!(a[1]&0x20000000))
            return copy_setting(values[i].text,a[2],a[3],wide,0);
        if (!values[i].numeric) return text_error(1004);
        unsigned count=wide ? 2 : 4;
        if (!a[3]) return count;
        if (!a[2]) return text_error(87);
        if (a[3]<count) return text_error(122);
        uint32_t number=strtoul(values[i].text,NULL,id==1 || id==9 ? 16 : 10);
        memcpy((void *)(uintptr_t)a[2],&number,sizeof number);
        return count;
    }
    return text_error(1004);
}

static uint32_t process_mode;
static uint32_t settings32(const char *name,const uint32_t *a)
{
    if (!strcmp(name,"GetUserDefaultLCID") || !strcmp(name,"GetThreadLocale"))
        return 0x409;
    if (!strcmp(name,"SetHandleCount")) return a[0];
    if (!strcmp(name,"SetErrorMode")) return __atomic_exchange_n(&process_mode,a[0],__ATOMIC_SEQ_CST);
    if (!strcmp(name,"GetErrorMode")) return __atomic_load_n(&process_mode,__ATOMIC_SEQ_CST);
    int wide=name[strlen(name)-1]=='W';
    if (!strncmp(name,"GetLocaleInfo",13)) return locale_info32(a,wide);
    return copy_setting(name[3]=='S' ? "C:\\Windows\\System32" : "C:\\Windows",a[0],a[1],wide,1);
}
