// Edit one ANSI profile entry, preserving unrelated lines byte for byte.
// Return false on binary/UTF-16 profiles instead of rewriting them as ANSI.
#include <stdio.h>
#include <string.h>
#include <strings.h>
static int ini_match32(const char *p,const char *end,const char *name)
{
    while (p<end && (*p==' ' || *p=='\t')) p++;
    while (end>p && (end[-1]==' ' || end[-1]=='\t')) end--;
    return (size_t)(end-p)==strlen(name) && !strncasecmp(p,name,end-p);
}

static int edit_ini32(FILE *out,const char *text,size_t size,const char *section,
                      const char *key,const char *value)
{
    if (memchr(text,0,size) || (size>=2 && (!memcmp(text,"\xff\xfe",2) ||
        !memcmp(text,"\xfe\xff",2))) || !*section || strpbrk(section,"]\r\n") ||
        (key && (!*key || strpbrk(key,"=\r\n"))) || (value && strpbrk(value,"\r\n"))) return 0;
    const char *end=text+size,*from=end,*to=end;
    int found=0;
    for (const char *line=text;line<end;) {
        const char *next=memchr(line,'\n',end-line);
        const char *stop=next ? next : end;
        next=next ? next+1 : end;
        const char *p=line;
        while (p<stop && (*p==' ' || *p=='\t')) ++p;
        if (p<stop && *p=='[') {
            const char *r=memchr(p,']',stop-p);
            if (r && found) {
                if (key) from=line;
                to=line;
                break;
            }
            if (r && ini_match32(p+1,r,section)) {
                found=1;
                if (!key) from=line;
            }
        } else if (found && key && p<stop && *p!=';') {
            const char *eq=memchr(p,'=',stop-p);
            if (eq && ini_match32(p,eq,key)) { from=line; to=next; break; }
        }
        line=next;
    }
    fwrite(text,1,from-text,out);
    if (key && value) {
        if (from>text && from[-1]!='\n') fputs("\r\n",out);
        if (!found) fprintf(out,"[%s]\r\n",section);
        fprintf(out,"%s=%s\r\n",key,value);
    }
    fwrite(to,1,end-to,out);
    return !ferror(out);
}
