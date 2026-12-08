/*
 * sim_main.c —— 电脑仿真入口
 *
 * 用法：./agri_sim <剧本文件> [轨迹CSV]
 * 剧本每行：<秒> <动作> [参数]
 *   12 UART GET              模拟上位机从串口发来一行指令
 *   20 KEY                   模拟按下模式切换键
 *   30 OLED out/oled_30.txt  把当前 OLED 画面导出成文本
 *   80 END                   结束
 * 采集控制、串口、云端三个线程与板端的三个任务一一对应，业务代码完全相同。
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agri_app.h"
#include "agri_config.h"
#include "mqtt_cloud.h"
#include "port.h"
#include "sim.h"

#define SCRIPT_MAX 64

typedef struct {
    double t;
    char   action[8];
    char   arg[96];
} ScriptStep;

static ScriptStep   g_steps[SCRIPT_MAX];
static int          g_stepCount = 0;
static volatile int g_stop = 0;

static void *SensorThread(void *arg)
{
    (void)arg;
    while (!g_stop) {
        uint32_t start = PortMillis();
        uint32_t used;
        AgriAppSensorTick();
        used = PortMillis() - start;
        PortSleepMs(used < AGRI_TICK_MS ? AGRI_TICK_MS - used : 1U);
    }
    return NULL;
}

static void *CloudThread(void *arg)
{
    static const CloudHooks hooks = {
        AgriAppBuildTelemetry,
        AgriAppPopEvent,
        AgriAppOnCloudCommand,
        NULL,
    };
    (void)arg;
    CloudRun(&hooks, &g_stop);
    return NULL;
}

static int LoadScript(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[160];
    if (f == NULL) {
        perror(path);
        return -1;
    }
    while (fgets(line, sizeof(line), f) != NULL && g_stepCount < SCRIPT_MAX) {
        ScriptStep *s = &g_steps[g_stepCount];
        char *nl = strpbrk(line, "\r\n");
        if (nl != NULL) {
            *nl = '\0';
        }
        if (line[0] == '#' || line[0] == '\0') {
            continue;
        }
        s->arg[0] = '\0';
        if (sscanf(line, "%lf %7s %95[^\n]", &s->t, s->action, s->arg) >= 2) {
            g_stepCount++;
        }
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    pthread_t sensor;
    pthread_t cloud;
    int i;

    if (argc < 2) {
        fprintf(stderr, "usage: %s <script> [trace.csv]\n", argv[0]);
        return 2;
    }
    if (LoadScript(argv[1]) != 0) {
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("\r\n===== Smart Agriculture (OpenHarmony / Hi3861) =====\r\n");
    SimStart(argc > 2 ? argv[2] : NULL);
    AgriAppInit();
    pthread_create(&sensor, NULL, SensorThread, NULL);
    pthread_create(&cloud, NULL, CloudThread, NULL);

    /* 主线程充当串口任务和“操作员”：按剧本时间点注入事件 */
    for (i = 0; i < g_stepCount && !g_stop; i++) {
        ScriptStep *s = &g_steps[i];
        while (SimSeconds() < s->t) {
            PortSleepMs(20);
        }
        if (strcmp(s->action, "UART") == 0) {
            char reply[192];
            printf("[UART] RX: %s\r\n", s->arg);
            AgriAppOnUartLine(s->arg, reply, sizeof(reply));
            printf("[UART] TX: %s", reply);
        } else if (strcmp(s->action, "KEY") == 0) {
            SimPressKey();
        } else if (strcmp(s->action, "OLED") == 0) {
            SimDumpOled(s->arg, CloudIsOnline());
        } else if (strcmp(s->action, "END") == 0) {
            g_stop = 1;
        }
    }
    g_stop = 1;
    pthread_join(sensor, NULL);
    pthread_join(cloud, NULL);
    printf("[SIM] finished at t=%.1fs\r\n", SimSeconds());
    return 0;
}
