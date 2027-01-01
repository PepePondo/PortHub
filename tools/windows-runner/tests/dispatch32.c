#include <windows.h>
#include <assert.h>
#define SEH32_HOST
#include "../src/exception32.inc"
_Static_assert(sizeof(EXCEPTION_RECORD)==80,"i386 exception record");
_Static_assert(sizeof(CONTEXT)==716 && offsetof(CONTEXT,Eip)==46*4 && offsetof(CONTEXT,Esp)==49*4,"i386 context");
static unsigned calls;
static word *chain,top,bottom;
static int inner;
word guest32_handler(word fn,const word *args,unsigned count)
{
    calls=10*calls+fn;
    if (count==1) {
        EXCEPTION_POINTERS *p=(void *)args[0];
        assert(p->ExceptionRecord->ExceptionCode==0xe0421001 && p->ContextRecord->Eip==0x401234);
        return fn==2 ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
    }
    assert(count==4 && *(word *)args[0]==0xe0421001);
    word *record=(void *)args[0], *dispatcher=(void *)args[3];
    if (fn==5) { *dispatcher=*(word *)args[1]; return 2; }
    if (fn==6) { assert(record[1]&NESTED); return 1; }
    if (fn==7) { *dispatcher=*(word *)args[1]; return 3; }
    if (fn==8) { *dispatcher=args[1]-8; return 3; }
    if (fn==9 && !inner) {
        exception32 nested={0};
        nested.record[0]=record[0];
        nested.record[1]=record[1]&UNWINDING;
        inner=1;
        assert(walk_frames(&nested,chain,bottom,top,!!nested.record[1],UINT32_MAX)==0);
        inner=0;
    } else if (fn==9) assert(record[1]&NESTED);
    return fn==4 ? 0 : 1;
}
int main(void)
{
    exception32 e={0};
    e.record[0]=0xe0421001;
    e.context[46]=0x401234;
    word frames[4]={0,3,UINT32_MAX,4};
    frames[0]=LOW(frames+2);
    word head=LOW(frames),low=head,high=head+sizeof frames;
    word second=registration("AddVectoredExceptionHandler",(word[]){0,2});
    word first=registration("AddVectoredExceptionHandler",(word[]){1,1});
    assert(dispatch_exception(&e,&head,low,high) && calls==12);
    assert(registration("RemoveVectoredExceptionHandler",&first));
    assert(!registration("RemoveVectoredExceptionHandler",&first));
    assert(registration("RemoveVectoredExceptionHandler",&second));
    calls=0;
    assert(dispatch_exception(&e,&head,low,high) && calls==34);
    assert(!walk_frames(&e,&head,low,high,1,frames[0]) && head==frames[0]);
    assert(walk_frames(&e,&head,low,high,1,0)<0);
    word f[6]={0,5,0,6,UINT32_MAX,3};
    f[0]=LOW(f+2); f[2]=LOW(f+4);
    bottom=head=LOW(f); top=head+sizeof f; chain=&head;
    calls=0;
    assert(!walk_frames(&e,&head,bottom,top,0,UINT32_MAX));
    assert(calls==563 && !(e.record[1]&NESTED));
    f[1]=7; calls=0;
    assert(!walk_frames(&e,&head,bottom,top,1,0) && calls==73 && head==UINT32_MAX);
    head=bottom; f[1]=8;
    assert(walk_frames(&e,&head,bottom,top,1,0)<0 && head==bottom);
    assert(walk_frames(&e,&head,bottom,top,1,bottom+4)<0 && head==bottom);
    f[1]=9; f[3]=3; calls=0;
    assert(!walk_frames(&e,&head,bottom,top,0,UINT32_MAX) && calls==993333);
    calls=0; e.record[1]=UNWINDING;
    assert(!walk_frames(&e,&head,bottom,top,1,0) && calls==933 && head==UINT32_MAX);
    e.record[1]=0;
    head=UINT32_MAX;
    assert(!registration("SetUnhandledExceptionFilter",(word[]){2}));
    assert(dispatch_exception(&e,&head,low,high));
    calls=0;
    assert(top_level32((word[]){LOW(e.pointers)})==UINT32_MAX && calls==2);
    assert(registration("SetUnhandledExceptionFilter",(word[]){0})==2);
    assert(top_level32((word[]){LOW(e.pointers)})==1 && calls==2);
    assert(!registration("SetUnhandledExceptionFilter",(word[]){2}));
    e.record[1]=EXCEPTION_NONCONTINUABLE;
    assert(!dispatch_exception(&e,&head,low,high));
    return 0;
}
