/*
 * port.h —— 系统服务适配层
 * 板端实现 port_ohos.c（CMSIS-RTOS2），电脑仿真实现 host/port_posix.c（pthread）。
 * 业务代码只调用这里的接口，因此同一份业务代码可以在电脑上先跑通再烧录。
 */
#ifndef PORT_H
#define PORT_H

#include <stdint.h>

typedef void *PortMutex;

PortMutex PortMutexCreate(void);
void      PortMutexLock(PortMutex m);
void      PortMutexUnlock(PortMutex m);
void      PortSleepMs(uint32_t ms);
uint32_t  PortMillis(void);   /* 上电以来的毫秒数 */

#endif /* PORT_H */
