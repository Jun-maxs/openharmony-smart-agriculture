/*
 * port_posix.c —— 系统服务适配层（电脑仿真，pthread）
 */
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include "port.h"

PortMutex PortMutexCreate(void)
{
    pthread_mutex_t *m = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    if (m != NULL) {
        pthread_mutex_init(m, NULL);
    }
    return m;
}

void PortMutexLock(PortMutex m)
{
    pthread_mutex_lock((pthread_mutex_t *)m);
}

void PortMutexUnlock(PortMutex m)
{
    pthread_mutex_unlock((pthread_mutex_t *)m);
}

void PortSleepMs(uint32_t ms)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000U);
    ts.tv_nsec = (long)(ms % 1000U) * 1000000L;
    nanosleep(&ts, NULL);
}

uint32_t PortMillis(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000U + (uint32_t)(ts.tv_nsec / 1000000L));
}
