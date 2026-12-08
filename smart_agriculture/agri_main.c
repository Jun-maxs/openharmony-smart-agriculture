/*
 * agri_main.c —— 程序入口（Hi3861 板端）
 *
 * 三个任务：
 *   SensorTask  优先级 Normal   每 500ms：采集 -> 滤波 -> 决策 -> 执行 -> 显示
 *   UartTask    优先级 Normal   阻塞读 UART1，逐行解析上位机指令并回复
 *   CloudTask   优先级 BelowNormal  Wi-Fi 联网 + MQTT 收发，网络慢不影响本地控制
 */
#include <stdio.h>
#include "ohos_init.h"
#include "cmsis_os2.h"
#include "agri_config.h"
#include "agri_app.h"
#include "mqtt_cloud.h"
#include "port.h"
#include "uart_link.h"
#include "wifi_sta.h"

#define SENSOR_STACK  4096
#define UART_STACK    2048
#define CLOUD_STACK   8192     /* MQTT 与 lwIP 调用栈较深 */

static volatile int g_stop = 0;

static void SensorTask(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t start = PortMillis();
        AgriAppSensorTick();
        uint32_t used = PortMillis() - start;
        PortSleepMs(used < AGRI_TICK_MS ? AGRI_TICK_MS - used : 1U);   /* 保持固定节拍 */
    }
}

static void UartTask(void *arg)
{
    char line[UART_LINE_MAX];
    char reply[192];
    (void)arg;
    UartLinkInit();
    UartLinkWrite("\r\nSmart Agriculture ready, send HELP\r\n");
    for (;;) {
        if (UartLinkReadLine(line, sizeof(line)) > 0) {
            printf("[UART] RX: %s\r\n", line);
            AgriAppOnUartLine(line, reply, sizeof(reply));
            UartLinkWrite(reply);
            printf("[UART] TX: %s", reply);
        }
    }
}

static int WaitWifi(void)
{
    if (WifiStaIsConnected()) {
        return 0;
    }
    return WifiStaConnect(AGRI_WIFI_SSID, AGRI_WIFI_PWD);
}

static void CloudTask(void *arg)
{
    static const CloudHooks hooks = {
        .buildTelemetry = AgriAppBuildTelemetry,
        .popEvent = AgriAppPopEvent,
        .onCommand = AgriAppOnCloudCommand,
        .waitNetwork = WaitWifi,
    };
    (void)arg;
    CloudRun(&hooks, &g_stop);
}

static void StartTask(const char *name, osThreadFunc_t fn, uint32_t stack, osPriority_t prio)
{
    osThreadAttr_t attr = {0};
    attr.name = name;
    attr.stack_size = stack;
    attr.priority = prio;
    if (osThreadNew(fn, NULL, &attr) == NULL) {
        printf("[MAIN] create %s failed\r\n", name);
    }
}

static void AgriEntry(void)
{
    printf("\r\n===== Smart Agriculture (OpenHarmony / Hi3861) =====\r\n");
    AgriAppInit();
    StartTask("SensorTask", SensorTask, SENSOR_STACK, osPriorityNormal);
    StartTask("UartTask", UartTask, UART_STACK, osPriorityNormal);
    StartTask("CloudTask", CloudTask, CLOUD_STACK, osPriorityBelowNormal);
}

APP_FEATURE_INIT(AgriEntry);
