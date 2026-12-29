// Process exit paths and std::exception ownership with guest calls recorded.
#include "src/msvc_runtime.h"
#include "bx.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char order[16];
static size_t next;
static int exit_code;
static char first = 'a', second = 'b', nested = 'c', dtor = 'd', quick = 'q';
void game_over(int code) { exit_code = code; }
uint64_t bx_call(void *fn, int nargs, ...)
{
    assert(next < sizeof order - 1);
    order[next++] = *(char *)fn;
    if (fn == &dtor) {
        assert(nargs == 3);
        va_list ap;
        va_start(ap, nargs);
        for (int i = 0; i < 3; ++i) assert(!va_arg(ap, uint64_t));
        va_end(ap);
    } else assert(!nargs);
    if (fn == &second) assert(!kd_atexit(&nested));
    return 0;
}

int main(void)
{
    assert(kd_atexit(NULL) && kd_at_quick_exit(NULL));
    assert(!kd_atexit(&first) && !kd_atexit(&second) && !kd_at_quick_exit(&quick));
    kd_register_tls_dtor(&dtor);
    kd_c_exit();
    assert(!next);
    kd_cexit();
    assert(!strcmp(order, "dbca"));
    kd_exit(12);
    assert(!strcmp(order, "dbca") && exit_code == 12);
    kd_quick_exit(17);
    assert(!strcmp(order, "dbcaq") && exit_code == 17);
    assert(!kd_set_invalid_parameter_handler(&first));
    assert(kd_set_invalid_parameter_handler(NULL) == &first);
    assert(!kd_set_purecall_handler(&second));
    assert(kd_set_purecall_handler(NULL) == &second);

    kd_exception_data source = {"borrowed", 0}, copy = {0};
    kd_exception_copy(&source, &copy);
    assert(!copy.owned && copy.message == source.message);
    kd_exception_destroy(&copy);
    source.message = strdup("owned");
    source.owned = 1;
    kd_exception_copy(&source, &copy);
    assert(copy.owned && copy.message != source.message);
    kd_exception_destroy(&source);
    assert(!strcmp(copy.message, "owned"));
    kd_exception_destroy(&copy);
    assert(!copy.message && !copy.owned);
    puts("MSVC runtime tests passed");
    return 0;
}
