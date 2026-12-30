// Windows Rewired falls back to legacy Unity Input when its desktop drivers
// aren't available. Expose the single shared XboxPad in that layout.
#include <jni.h>
#include "legacy_pad.h"

static pthread_mutex_t joy_lock = PTHREAD_MUTEX_INITIALIZER;
static LegacyPad joy = {.axes = {[4] = -1, [5] = -1}};

JNIEXPORT void JNICALL Java_dev_porthub_unityrunner_XboxPad_updateLegacy(
    JNIEnv* env, jclass cls, jint buttons, jint left, jint right, jint lx, jint ly, jint rx, jint ry)
{
    LegacyPad next = legacy_pad_state(buttons, left, right, lx, ly, rx, ry);
    pthread_mutex_lock(&joy_lock);
    joy = next;
    pthread_mutex_unlock(&joy_lock);
}

enum { JOY_NAMES = 1, JOY_KEY, JOY_AXIS };
static int legacy_pad_query(const char* name)
{
    if (!strcmp(name, "UnityEngine.Input::GetJoystickNames")) return JOY_NAMES;
    if (!strcmp(name, "UnityEngine.Input::GetKeyInt")) return JOY_KEY;
    if (!strcmp(name, "UnityEngine.Input::GetAxis") || !strcmp(name, "UnityEngine.Input::GetAxisRaw")) return JOY_AXIS;
    return 0;
}

static void legacy_pad_read(int query, u64 arg, u64* ret)
{
    if (query == JOY_NAMES && ret[0])
    {
        // One virtual controller, including when only the touch layout is enabled.
        u64 elem = C(il2cpp_class_get_element_class, 1, C(il2cpp_object_get_class, 1, ret[0]));
        u64 out = C(il2cpp_array_new, 2, elem, (u64)1);
        if (!out) return;
        u64 name = C(il2cpp_string_new, 1, (u64)"Wireless Controller");
        if (!name) return;
        il2cpp_gc_wbarrier_set_field((void*)out, (void**)(out + 0x20), (void*)name);
        ret[0] = out;
    }
    else if (query == JOY_KEY && arg >= 330 && arg < 510)
    {
        pthread_mutex_lock(&joy_lock);
        ret[0] = legacy_button(joy.buttons, (int)arg);
        pthread_mutex_unlock(&joy_lock);
    }
    else if (query == JOY_AXIS && arg)
    {
        // IL2CPP string after the object header: length, then UTF-16 code units.
        int axis = legacy_axis((const uint16_t*)(arg + 20), *(const int32_t*)(arg + 16));
        if (!axis) return;
        pthread_mutex_lock(&joy_lock);
        memcpy(&ret[2], &joy.axes[axis], sizeof(float));
        pthread_mutex_unlock(&joy_lock);
    }
}
