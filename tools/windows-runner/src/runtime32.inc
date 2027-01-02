// GUI subsystem. There is no console, host process launcher or clock
// setter. Report failure to callers instead of returning fictitious handles.
uint32_t guest32_runtime(const char *op,const uint32_t *a)
{
    if (!strcmp(op,"exit")) {
        guest32_end_tls(0);
        log_elapsed(a[0]);
        _exit(a[0]);
    }
    if (!strcmp(op,"_purecall") || !strcmp(op,"?terminate@@YAXXZ")) {
        fprintf(stderr,"[i386] fatal CRT call %s\n",op);
        log_elapsed(3);
        _exit(3);
    }
    if (!strcmp(op,"ExitThread")) {
        x64emu_t *emu=bx_current_emu();
        R_RAX=a[0];
        R_RIP=(uintptr_t)&gates[COUNT];
        transfer32(emu,UINT32_MAX);
        emu->quit=1;
        return a[0];
    }
    if (!strcmp(op,"GetExitCodeProcess")) {
        if (a[0]!=UINT32_MAX || !a[1]) { set_last_error(6); return 0; }
        *(uint32_t *)(uintptr_t)a[1]=259;
        return 1;
    }
    if (!strcmp(op,"GetConsoleCP") || !strcmp(op,"GetConsoleOutputCP") || strstr(op,"Console")) {
        set_last_error(6);
        return 0;
    }
    if (!strncmp(op,"CreateProcess",13) || !strcmp(op,"Beep")) { set_last_error(50); return 0; }
    if (!strcmp(op,"SetLocalTime")) { set_last_error(1314); return 0; }
    if (!strcmp(op,"OutputDebugStringA")) {
        // Avoid logging arbitrary game or account strings on Android.
        return 0;
    }
    if (!strcmp(op,"EnumSystemLocalesA")) {
        if (!a[0]) { set_last_error(87); return 0; }
        const uint32_t args[]={0};
        callback32(a[0],args,1,"00000409",9,0);
        return 1;
    }
    if (!strcmp(op,"IsValidLocale")) return a[0]==0x409 && (a[1]==1 || a[1]==2);
    if (!strncmp(op,"IsDBCSLeadByte",14)) {
        if (!op[14]) return 0; // guest ACP is UTF-8
        unsigned b=a[1]&255;
        if (a[0]==932) return (b>=129 && b<=159) || (b>=224 && b<=252);
        return (a[0]==936 || a[0]==949 || a[0]==950) && b>=129 && b<=254;
    }
    if (!strcmp(op,"IsProcessorFeaturePresent")) {
        switch (a[0]) {
            case 2: case 3: case 6: case 8: case 10: return 1; // CX8, MMX, SSE, RDTSC, SSE2
            default: return 0;
        }
    }
    if (!strcmp(op,"GlobalMemoryStatus")) {
        if (!a[0]) return 0;
        uint64_t total=(uint64_t)sysconf(_SC_PHYS_PAGES)*page;
        uint64_t avail=(uint64_t)sysconf(_SC_AVPHYS_PAGES)*page;
        if (avail>total) avail=total;
        uint32_t size=total>UINT32_MAX ? UINT32_MAX : total;
        uint32_t freebytes=avail>UINT32_MAX ? UINT32_MAX : avail;
        uint32_t info[8]={32,total ? (total-avail)*100/total : 0,size,freebytes,size,freebytes,
            0x7ffe0000,freebytes>0x7ffe0000 ? 0x7ffe0000 : freebytes};
        memcpy((void *)(uintptr_t)a[0],info,sizeof info);
        return 0;
    }
    set_last_error(50);
    return 0;
}
