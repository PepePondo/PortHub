// RT_BITMAP contains a DIB header, palette and DWORD-aligned rows.
// Expand indexed resources into the display format without retaining
// pointers into the module. Only BI_RGB is supported.
static word resource_bitmap32(const uint8_t *data,word length)
{
    info32 info;
    if (length<sizeof info) return 0;
    memcpy(&info,data,sizeof info);
    if (info.size!=40 || info.planes!=1 || info.compression || info.width<1 ||
        info.width>8192 || !info.height || info.height< -8192 || info.height>8192) return 0;
    unsigned bits=info.bpp;
    if (bits!=1 && bits!=4 && bits!=8 && bits!=24 && bits!=32) return 0;
    word count=info.colors;
    if (bits<=8 && !count) count=1u<<bits;
    if (count>256 || count>(length-40)/4) return 0;
    const uint8_t *palette=data+40,*rows=palette+count*4;
    word stride=((info.width*bits+31)/32)*4;
    if ((length-40-count*4)/stride<(word)abs(info.height)) return 0;
    word id=new_image(info.width,info.height,4,0);
    bitmap *b=find_image(id);
    if (!b) return 0;
    for (int y=0;y<b->height;y++) {
        const uint8_t *row=rows+(info.height<0 ? y : b->height-1-y)*stride;
        uint8_t *dst=pixel(b,0,y);
        for (unsigned x=0;x<(unsigned)b->width;x++,dst+=4) {
            if (bits>=24) memcpy(dst,row+x*(bits/8),3);
            else {
                unsigned offset=x*bits;
                unsigned idx=(row[offset/8]>>(8-bits-offset%8))&((1u<<bits)-1);
                if (idx>=count) {
                    free(b->bits);
                    *b=(bitmap){0};
                    return 0;
                }
                memcpy(dst,palette+idx*4,3);
            }
        }
    }
    return id;
}

static word create_bitmap32(const word *a)
{
    if (a[2]!=1 || (a[3]!=1 && a[3]!=24 && a[3]!=32) || a[0]>8192 || a[1]>8192) return 0;
    int mono=a[3]==1 || !a[0] || !a[1];
    word id=(!a[0] || !a[1]) ? new_image(1,1,4,0) :
        new_image(a[0],a[1],mono ? 4 : a[3]/8,0);
    bitmap *b=find_image(id);
    if (!b) return 0;
    b->mono=mono;
    if (a[4] && a[0] && a[1]) {
        const uint8_t *src=(void *)(uintptr_t)a[4];
        unsigned stride=((a[0]*a[3]+15)/16)*2;
        for (int y=0;y<b->height;y++,src+=stride) {
            uint8_t *dst=pixel(b,0,y);
            if (!mono) memcpy(dst,src,b->width*b->bytes);
            else for (int x=0;x<b->width;x++)
                memset(dst+4*x,(src[x/8]&(128>>(x%8))) ? 255 : 0,3);
        }
    }
    return id;
}
