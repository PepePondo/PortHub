#include <windows.h>
#ifdef HOST_PROFILE
#include "../src/ini32.inc"
#include <assert.h>
static void check(const char *in,const char *key,const char *value,const char *expected)
{
    FILE *f=fopen("profile-scratch.tmp","w+bx");
    assert(f && edit_ini32(f,in,strlen(in),"video",key,value));
    rewind(f);
    char buf[256]={0};
    assert(fread(buf,1,sizeof buf,f)==strlen(expected) && !strcmp(buf,expected));
    assert(!fclose(f) && !remove("profile-scratch.tmp"));
}
int main(void)
{
    check("","Mode","1","[video]\r\nMode=1\r\n");
    check("[Video]\n;comment\n Mode =2\n[x]\ny=z","mode","3","[Video]\n;comment\nmode=3\r\n[x]\ny=z");
    check("[video]\n[x]\n","mode","3","[video]\nmode=3\r\n[x]\n");
    check("[Video]\nmode=3\n[x]\n","Mode",NULL,"[Video]\n[x]\n");
    check("[Video]\nmode=3\n[x]\n",NULL,NULL,"[x]\n");
    check("[x]\ny=z","a","b","[x]\ny=z\r\n[video]\r\na=b\r\n");
    return 0;
}
#else
void start(void)
{
    char path[1024],buf[128];
    DWORD n=GetFullPathNameA("profile-test.ini",sizeof path,path,NULL);
    if (!n || n>=sizeof path) ExitProcess(1);
    HANDLE h=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    if (h==INVALID_HANDLE_VALUE || !CloseHandle(h)) ExitProcess(2);
    if (!WritePrivateProfileStringA("Video","Mode","1",path) ||
        !WritePrivateProfileStringA("Video","Mode","2",path) ||
        !WritePrivateProfileStringA("Sound","Vol","3",path) ||
        !WritePrivateProfileStringA("Video",NULL,NULL,path)) ExitProcess(3);
    h=CreateFileA(path,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL);
    if (h==INVALID_HANDLE_VALUE || !ReadFile(h,buf,sizeof buf,&n,NULL) ||
        !CloseHandle(h) || !DeleteFileW(L"profile-test.ini")) ExitProcess(4);
    if (n<14 || buf[1]!='S' || buf[13]!='3') ExitProcess(5);
    ExitProcess(0);
}
#endif
