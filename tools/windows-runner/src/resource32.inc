// Numeric PE resources in an already mapped image. Directory offsets are
// relative to the resource root, but data entries use image RVAs.
static uint32_t resource_word32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v,p,sizeof v);
    return v;
}

static const uint8_t *resource32(const uint8_t *image,uint32_t size,uint32_t root,
                                uint32_t bytes,uint32_t type,uint32_t id,uint32_t *length)
{
    if (!root || root>size || bytes>size-root || id>65535) return NULL;
    const uint8_t *dir=image+root;
    uint32_t at=0;
    for (unsigned depth=0;depth<3;depth++) {
        if (at>bytes || bytes-at<16) return NULL;
        uint32_t count=resource_word32(dir+at+12);
        uint32_t named=count&65535,ids=count>>16;
        at+=16;
        if (!ids || named+ids>(bytes-at)/8) return NULL;
        const uint8_t *item=dir+at+8*named;
        uint32_t index=0;
        if (depth<2) {
            uint32_t key=depth ? id : type;
            while (index<ids && resource_word32(item+8*index)!=key) index++;
            if (index==ids) return NULL;
        } // Prefer the first available language, normally neutral.
        uint32_t target=resource_word32(item+8*index+4);
        if ((target>>31)!=(depth!=2)) return NULL;
        at=target&0x7fffffff;
    }
    if (at>bytes || bytes-at<16) return NULL;
    uint32_t rva=resource_word32(dir+at),len=resource_word32(dir+at+4);
    if (rva>size || !len || len>size-rva) return NULL;
    *length=len;
    return image+rva;
}
