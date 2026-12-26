#include <stddef.h>

/*
 * Link-time zero-heap trap:
 * Intentionally left undefined so that if any translation unit or library
 * references malloc/calloc/realloc/free (or newlib _*_r variants), the GNU
 * linker immediately aborts with an undefined reference error.
 */
extern void __forbidden_dynamic_heap_call(void);

void *__wrap_malloc(size_t size) {
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void *__wrap_calloc(size_t nmemb, size_t size) {
    (void)nmemb;
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void *__wrap_realloc(void *ptr, size_t size) {
    (void)ptr;
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void __wrap_free(void *ptr) {
    (void)ptr;
    __forbidden_dynamic_heap_call();
}

void *__wrap__malloc_r(void *reent, size_t size) {
    (void)reent;
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void *__wrap__calloc_r(void *reent, size_t nmemb, size_t size) {
    (void)reent;
    (void)nmemb;
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void *__wrap__realloc_r(void *reent, void *ptr, size_t size) {
    (void)reent;
    (void)ptr;
    (void)size;
    __forbidden_dynamic_heap_call();
    return NULL;
}

void __wrap__free_r(void *reent, void *ptr) {
    (void)reent;
    (void)ptr;
    __forbidden_dynamic_heap_call();
}
