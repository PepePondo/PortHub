// Process-scoped MSVC startup and termination state for the Windows runner.
#include "msvc_runtime.h"
#include "bx.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

extern void game_over(int code);

typedef struct callback {
    struct callback *next;
    void *fn;
} callback_t;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static callback_t *normal, *quick;
static void *tls_dtor, *purecall_handler, *invalid_handler;

static int push(callback_t **head, void *fn)
{
    if (!fn) return -1;
    callback_t *item = malloc(sizeof *item);
    if (!item) return -1;
    pthread_mutex_lock(&lock);
    *item = (callback_t){*head, fn};
    *head = item;
    pthread_mutex_unlock(&lock);
    return 0;
}

// Pop before invoking guest code. A destructor may register another callback.
static void drain(callback_t **head)
{
    for (;;) {
        pthread_mutex_lock(&lock);
        callback_t *item = *head;
        if (item) *head = item->next;
        pthread_mutex_unlock(&lock);
        if (!item) return;
        void *fn = item->fn;
        free(item);
        bx_call(fn, 0);
    }
}

int kd_atexit(void *fn) { return push(&normal, fn); }
int kd_at_quick_exit(void *fn) { return push(&quick, fn); }
void kd_register_tls_dtor(void *fn) { __atomic_store_n(&tls_dtor, fn, __ATOMIC_RELEASE); }

void kd_cexit(void)
{
    void *fn = __atomic_exchange_n(&tls_dtor, NULL, __ATOMIC_ACQ_REL);
    if (fn) bx_call(fn, 3, (uint64_t)0, (uint64_t)0, (uint64_t)0);
    drain(&normal);
}

// _c_exit returns without running destructors or flushing streams.
void kd_c_exit(void) {}
void kd_exit(int code) { kd_cexit(); game_over(code); }
void kd_quick_exit(int code) { drain(&quick); game_over(code); }

// MSVC x64 std::exception stores a message pointer followed by an ownership
// byte. Borrowed messages keep their identity. Owned messages need a deep copy.
void kd_exception_copy(const kd_exception_data *from, kd_exception_data *to)
{
    if (from == to) return;
    if (from->owned && from->message) {
        to->message = strdup(from->message);
        to->owned = to->message != NULL;
    } else {
        to->message = from->message;
        to->owned = 0;
    }
}
void kd_exception_destroy(kd_exception_data *data)
{
    if (data->owned) free((void *)data->message);
    data->message = NULL;
    data->owned = 0;
}

void *kd_set_purecall_handler(void *handler)
{
    return __atomic_exchange_n(&purecall_handler, handler, __ATOMIC_ACQ_REL);
}
void *kd_set_invalid_parameter_handler(void *handler)
{
    return __atomic_exchange_n(&invalid_handler, handler, __ATOMIC_ACQ_REL);
}
_Noreturn void kd_purecall(void)
{
    void *fn = __atomic_load_n(&purecall_handler, __ATOMIC_ACQUIRE);
    if (fn) bx_call(fn, 0);
    abort();
}
_Noreturn void kd_invalid_parameter(void)
{
    void *fn = __atomic_load_n(&invalid_handler, __ATOMIC_ACQUIRE);
    if (fn) bx_call(fn, 5, (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)0);
    abort();
}
