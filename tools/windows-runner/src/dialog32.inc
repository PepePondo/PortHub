#include "dialog_template32.inc"

extern int guest32_modal(const dialog32 *,int *);
extern int guest32_popup_visibility(u32,int);
static _Thread_local dialog32 *current_dialog32;
static _Atomic u32 dialog_serial32;

static u32 run_dialog32(const u32 *a)
{
    if (current_dialog32 || a[3]<65536) return UINT32_MAX;
    u32 len;
    const uint8_t *data=guest32_resource(a[0],5,a[1],&len);
    if (!data) return UINT32_MAX;
    dialog32 *d=calloc(1,sizeof *d);
    if (!d) return UINT32_MAX;
    if (!parse_dialog32(d,data,len)) {
        fprintf(stderr,"[i386] unsupported dialog template\n");
        free(d);
        return UINT32_MAX;
    }
    d->handle=0x30000000|((atomic_fetch_add(&dialog_serial32,1)&0xfffff)<<5);
    d->proc=a[3];
    d->owner=a[2];
    d->focus=dialog_tab32(d,0,0);
    current_dialog32=d;
    guest32_window_call(d->proc,d->handle,0x110,d->focus,a[4],NULL); // WM_INITDIALOG
    while (!d->ended) {
        int selected=d->selection;
        if (d->hidden) break;
        int id=guest32_modal(d,&selected);
        if (id<=0) break;
        if (selected>=0 && selected<d->rows && selected!=d->selection) {
            d->selection=selected;
            for (int i=0;i<d->count;i++) {
                control32 *c=d->items+i;
                if (c->kind==131 && (c->style&1))
                    guest32_window_call(d->proc,d->handle,0x111,0x10000|c->id,d->handle+1+i,NULL);
            }
        }
        if (d->ended) break;
        u32 child=dialog_item32(d,id);
        if (!child && id!=2) break;
        u32 handled=guest32_window_call(d->proc,d->handle,0x111,id,child,NULL);
        if (!d->ended && !handled && (id==1 || id==2)) {
            d->result=id;
            d->ended=1;
        }
    }
    guest32_window_call(d->proc,d->handle,2,0,0,NULL);
    guest32_window_call(d->proc,d->handle,0x82,0,0,NULL);
    current_dialog32=NULL;
    u32 result=d->ended ? d->result : UINT32_MAX;
    free(d);
    return result;
}

static u32 list_message32(dialog32 *d,u32 msg,u32 wp,u32 lp,int wide)
{
    switch (msg) {
        case 0x180: { // LB_ADDSTRING
            if (d->rows>=DIALOG_ROWS32) return (u32)-2;
            u16 *s=d->strings[d->rows];
            memset(s,0,sizeof d->strings[0]);
            if (!read_key32(s,DIALOG_TEXT32,lp,wide)) return UINT32_MAX;
            return d->rows++;
        }
        case 0x184: d->rows=0; d->selection=-1; return 0;
        case 0x186:
            if (wp==UINT32_MAX) d->selection=-1;
            else if (wp<(u32)d->rows) d->selection=wp;
            else return UINT32_MAX;
            return d->selection;
        case 0x188: return d->selection;
        case 0x18b: return d->rows;
        case 0x189: case 0x18a: {
            if (wp>=(u32)d->rows || (msg==0x189 && !lp)) return UINT32_MAX;
            const u16 *s=d->strings[wp];
            unsigned n=0;
            if (wide) {
                while (s[n]) n++;
                if (msg==0x189) memcpy((void *)(uintptr_t)lp,s,2*(n+1));
            } else {
                char *p=w2u(s,-1);
                if (!p) return UINT32_MAX;
                n=strlen(p);
                if (msg==0x189) memcpy((void *)(uintptr_t)lp,p,n+1);
                free(p);
            }
            return n;
        }
        default: return UINT32_MAX;
    }
}

// Return 1 only for calls handled by the modal window. Other window
// messages must still reach the normal single-window dispatcher.
static int dialog_request32(const char *name,const u32 *a,u32 *result)
{
    dialog32 *d=current_dialog32;
    *result=0;
    if (!strcmp(name,"WinHelpA")) {
        // There is no Windows Help service on Android. Report the failure
        // to the caller without opening a file or following a help command.
        fprintf(stderr,"[i386] WinHelpA unavailable on Android (command %u)\n",a[2]);
        set_last_error(50); // ERROR_NOT_SUPPORTED
        return 1;
    }
    if (!strncmp(name,"DialogBoxParam",14)) {
        *result=run_dialog32(a);
        return 1;
    }
    if (!strcmp(name,"ShowOwnedPopups")) {
        if (!d) return 0; // Visible prompt may belong to a different guest thread.
        if (d->owner==a[0] && d->hidden==!!a[1]) {
            d->hidden=!a[1];
            guest32_window_call(d->proc,d->handle,0x18,!!a[1],a[1] ? 3 : 1,NULL);
        }
        *result=1;
        return 1;
    }
    if (!d || !a) return 0;
    int root=a[0]==d->handle,i=dialog_index32(d,a[0]);
    if (!strcmp(name,"GetLastActivePopup") && a[0]==d->owner && !d->hidden) {
        *result=d->handle;
        return 1;
    }
    if (!strcmp(name,"GetFocus")) { *result=d->focus; return 1; }
    if (!strcmp(name,"GetActiveWindow") || !strcmp(name,"GetForegroundWindow")) {
        *result=d->handle;
        return 1;
    }
    if (!root && i<0) return 0;
    control32 *c=root ? NULL : d->items+i;
    if (!strcmp(name,"EndDialog")) {
        if (root && !d->ended) { d->ended=1; d->result=a[1]; *result=1; }
    } else if (root && !strcmp(name,"SendDlgItemMessageA")) {
        u32 item=dialog_item32(d,a[1]);
        if (item) dialog_request32("SendMessageA",(u32[]){item,a[2],a[3],a[4]},result);
    } else if (!strcmp(name,"GetDlgItem")) *result=root ? dialog_item32(d,a[1]) : 0;
    else if (!strcmp(name,"GetDlgCtrlID")) *result=c ? c->id : 0;
    else if (!strcmp(name,"GetNextDlgTabItem")) *result=root ? dialog_tab32(d,a[1],a[2]!=0) : 0;
    else if (!strcmp(name,"GetParent")) *result=root ? d->owner : d->handle;
    else if (!strcmp(name,"IsChild")) *result=root && dialog_index32(d,a[1])>=0;
    else if (!strcmp(name,"IsWindow")) *result=1;
    else if (!strcmp(name,"IsWindowVisible")) *result=!d->hidden && (!c || (c->style&0x10000000));
    else if (!strcmp(name,"IsWindowEnabled")) *result=!c || !(c->style&0x08000000);
    else if (c && !strcmp(name,"EnableWindow")) {
        *result=!!(c->style&0x08000000);
        if (a[1]) c->style&=~0x08000000u;
        else c->style|=0x08000000;
    } else if (c && !strcmp(name,"SetFocus")) {
        if (!(c->style&0x08000000)) { *result=d->focus; d->focus=a[0]; }
    } else if (!strncmp(name,"SetWindowText",13)) {
        u16 temp[DIALOG_TEXT32]={0};
        if (!a[1] || read_key32(temp,DIALOG_TEXT32,a[1],name[13]=='W')) {
            memcpy(c ? c->text : d->title,temp,sizeof temp);
            *result=1;
        }
    } else if (!strncmp(name,"SendMessage",11)) {
        if (root) *result=guest32_window_call(d->proc,d->handle,a[1],a[2],a[3],NULL);
        else if (c->kind==131) *result=list_message32(d,a[1],a[2],a[3],name[11]=='W');
        else if (c->kind==128 && a[1]==0xf5 && !(c->style&0x08000000))
            guest32_window_call(d->proc,d->handle,0x111,c->id,a[0],NULL);
    } else return 0;
    return 1;
}
