/*
 * mqtt_cloud.h —— MQTT 设备上云：连接、订阅、上报、指令下发、心跳与断线重连
 */
#ifndef MQTT_CLOUD_H
#define MQTT_CLOUD_H

#include <stddef.h>

typedef struct {
    /* 生成周期上报数据，返回长度，<0 表示本次不发 */
    int  (*buildTelemetry)(char *buf, size_t n);
    /* 取出待发的报警事件，返回长度，<=0 表示没有 */
    int  (*popEvent)(char *buf, size_t n);
    /* 执行云端指令，把回执 JSON 写入 ack */
    void (*onCommand)(const char *payload, size_t len, char *ack, size_t ackLen);
    /* 联网前的准备，例如等 Wi-Fi；返回 0 才继续连接 */
    int  (*waitNetwork)(void);
} CloudHooks;

/* 在网络任务中调用，内部循环处理重连，stop 置 1 时返回 */
void CloudRun(const CloudHooks *hooks, volatile int *stop);

/* 当前 MQTT 是否在线（给显示屏和串口查询用） */
int  CloudIsOnline(void);

#endif /* MQTT_CLOUD_H */
