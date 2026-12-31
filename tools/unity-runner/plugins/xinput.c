/* XInputDotNetPure's two native entry points. Android sends input on the UI thread, Mono polls on the game thread. */
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint16_t buttons;
    uint8_t left, right;
    int16_t lx, ly, rx, ry;
} Pad;
typedef struct { uint32_t packet; Pad pad; } State;
_Static_assert(sizeof(State) == 16, "XINPUT_STATE layout");

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static State current;

JNIEXPORT void JNICALL Java_dev_porthub_unityrunner_XboxPad_update(
    JNIEnv *env, jclass cls, jint buttons, jint left, jint right, jint lx, jint ly, jint rx, jint ry) {
    (void)env; (void)cls;
    Pad next = { buttons, left, right, lx, ly, rx, ry };
    pthread_mutex_lock(&lock);
    if (memcmp(&current.pad, &next, sizeof(next)) != 0) {
        current.pad = next;
        current.packet++;
    }
    pthread_mutex_unlock(&lock);
}

uint32_t XInputGamePadGetState(uint32_t index, State *out) {
    if (!out) return 87;
    if (index != 0) { memset(out, 0, sizeof(*out)); return 1167; }
    pthread_mutex_lock(&lock);
    *out = current;
    pthread_mutex_unlock(&lock);
    return 0;
}

void XInputGamePadSetState(uint32_t index, float left, float right) {
    (void)index; (void)left; (void)right; /* No rumble. */
}
