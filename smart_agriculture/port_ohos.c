/*
 * port_ohos.c —— 系统服务适配层（OpenHarmony LiteOS-M / CMSIS-RTOS2）
 */
#include "cmsis_os2.h"
#include "hi_time.h"
#include "port.h"

#define PORT_TICK_MS 10U   /* Hi3861 默认 100Hz 系统节拍 */

PortMutex PortMutexCreate(void)
{
    return (PortMutex)osMutexNew(NULL);
}

void PortMutexLock(PortMutex m)
{
    (void)osMutexAcquire((osMutexId_t)m, osWaitForever);
}

void PortMutexUnlock(PortMutex m)
{
    (void)osMutexRelease((osMutexId_t)m);
}

void PortSleepMs(uint32_t ms)
{
    uint32_t ticks = (ms + PORT_TICK_MS - 1U) / PORT_TICK_MS;
    (void)osDelay(ticks == 0U ? 1U : ticks);
}

uint32_t PortMillis(void)
{
    return (uint32_t)hi_get_milli_seconds();
}
