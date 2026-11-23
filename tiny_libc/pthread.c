#include <pthread.h>

static void pthread_entry(void (*start_routine)(void *), void *arg)
{
    start_routine(arg);
    sys_exit();
}

/* TODO:[P4-task4] pthread_create/wait */
void pthread_create(pthread_t *thread,
                   void (*start_routine)(void*),
                   void *arg)
{
    /* TODO: [p4-task4] implement pthread_create */
    pthread_t tid = sys_pthread_create((uintptr_t)pthread_entry, start_routine, arg);
    *thread = tid;
}

int pthread_join(pthread_t thread)
{
    /* TODO: [p4-task4] implement pthread_join */
    return sys_pthread_join(thread);
}
