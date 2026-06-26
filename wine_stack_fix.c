/*
 * wine_stack_fix.c
 * Forces a minimum 8MB stack for all Wine threads.
 * EAC calls CreateThread(NULL, 0x100000, ...) — 1MB explicit stack.
 * Wine passes that directly to pthread_attr_setstack before pthread_create.
 * We intercept here and swap in a larger mmap if the stack is under 8MB.
 *
 * Build:
 *   gcc -O2 -shared -fPIC -o wine_stack_fix.so wine_stack_fix.c -ldl -lpthread
 *
 * Use:
 *   Add  LD_PRELOAD=/path/to/wine_stack_fix.so  to Lutris env vars.
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <sys/mman.h>
#include <stddef.h>
#include <string.h>

#define MIN_STACK_SIZE  (8UL * 1024 * 1024)   /* 8 MB */
#define GUARD_SIZE      (4096UL)               /* 4 KB guard page */

int pthread_attr_setstack(pthread_attr_t *attr, void *stackaddr, size_t stacksize)
{
    static int (*real_setstack)(pthread_attr_t *, void *, size_t) = NULL;
    if (!real_setstack)
        real_setstack = dlsym(RTLD_NEXT, "pthread_attr_setstack");

    /* Only intervene when Wine hands us a stack below our minimum */
    if (stacksize < MIN_STACK_SIZE) {
        size_t total = MIN_STACK_SIZE + GUARD_SIZE;
        void *mem = mmap(NULL, total,
                         PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK,
                         -1, 0);
        if (mem != MAP_FAILED) {
            /* Protect the bottom page as a guard */
            mprotect(mem, GUARD_SIZE, PROT_NONE);
            stackaddr = (char *)mem + GUARD_SIZE;
            stacksize = MIN_STACK_SIZE;
        }
        /* If mmap failed, fall through with whatever Wine gave us */
    }

    return real_setstack(attr, stackaddr, stacksize);
}
