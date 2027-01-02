// Win64 DXVK's adapter scan uses DISPLAY_DEVICEA, whose string fields
// occupy half the space of DISPLAY_DEVICEW.
static const char name[] = "\\\\.\\DISPLAY1";
static const char monitor_name[] = "\\\\.\\DISPLAY1\\Monitor0";

typedef struct {
    uint32_t size;
    char device[32], description[128];
    uint32_t flags;
    char id[128], key[128];
} display_a;
_Static_assert(sizeof(display_a)==424,"DISPLAY_DEVICEA");

static int enum_devices_a(const char *parent,uint32_t index,display_a *out,uint32_t flags)
{
    (void)flags;
    if (index || !out || out->size<sizeof *out) return 0;
    *out=(display_a){.size=out->size,.flags=parent ? 3 : 5};
    strcpy(out->device,parent ? monitor_name : name);
    strcpy(out->description,parent ? "Android Display" : "Android Vulkan");
    return 1;
}
