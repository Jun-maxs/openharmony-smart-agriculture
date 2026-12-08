/*
 * agri_app.h —— 应用层：把采集、滤波、控制、执行、显示、串口、云端串成一个系统
 * 板端由 agri_main.c 创建任务调用，电脑仿真由 host/sim_main.c 调用。
 */
#ifndef AGRI_APP_H
#define AGRI_APP_H

#include <stddef.h>
#include "agri_control.h"

void AgriAppInit(void);

/* 采集控制任务每 AGRI_TICK_MS 调用一次 */
void AgriAppSensorTick(void);

/* 串口收到一行指令，reply 为要回给上位机的文本 */
void AgriAppOnUartLine(const char *line, char *reply, size_t n);

/* 云端钩子 */
int  AgriAppBuildTelemetry(char *buf, size_t n);
int  AgriAppPopEvent(char *buf, size_t n);
void AgriAppOnCloudCommand(const char *payload, size_t len, char *ack, size_t n);

/* 读取一份状态快照（加锁拷贝） */
void AgriAppSnapshot(AgriState *out);

#endif /* AGRI_APP_H */
