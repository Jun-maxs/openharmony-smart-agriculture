/*
 * agri_app.c —— 应用层
 *
 * 数据流：DHT11/光照 ADC -> 滑动平均滤波 -> 控制决策 -> PWM/GPIO 执行 -> OLED 显示
 *                                               |-> 串口报文 / MQTT 上报 / 报警事件
 * 共享状态 g_state 由互斥锁保护：采集任务写，串口任务和网络任务读写。
 */
#include <stdio.h>
#include <string.h>
#include "agri_config.h"
#include "agri_app.h"
#include "agri_cmd.h"
#include "actuator.h"
#include "data_filter.h"
#include "mqtt_cloud.h"
#include "port.h"
#include "sensor_dht11.h"
#include "sensor_light.h"

#define REPORT_EVERY_TICKS 4      /* 串口每 2s 打印一行数据 */

static AgriState       g_state;
static PortMutex       g_lock;
static MovingAvgFilter g_fTemp;
static MovingAvgFilter g_fHum;
static MovingAvgFilter g_fLight;
static uint32_t        g_tick = 0;
static int             g_dhtFailRun = 0;
static int             g_dhtEverOk = 0;
static uint16_t        g_pendingEvent = 0;
static unsigned int    g_seq = 0;

void AgriAppInit(void)
{
    g_lock = PortMutexCreate();
    AgriInit(&g_state);
    FilterInit(&g_fTemp, AGRI_TEMP_WINDOW, AGRI_TEMP_MAX_STEP);
    FilterInit(&g_fHum, AGRI_HUM_WINDOW, AGRI_HUM_MAX_STEP);
    FilterInit(&g_fLight, AGRI_LIGHT_WINDOW, AGRI_LIGHT_MAX_STEP);
    Dht11Init();
    LightInit();
    ActuatorInit();
    KeyInit();
    DisplayInit();
    printf("[APP] init done: tick=%dms dht11=%dms telemetry=%dms\r\n", AGRI_TICK_MS,
           AGRI_TICK_MS * AGRI_DHT11_EVERY_TICKS, AGRI_TELEMETRY_MS);
}

/* 读 DHT11 并滤波；返回温湿度当前是否有效 */
static int SampleDht11(void)
{
    Dht11Data d;
    Dht11Status st = Dht11Read(&d);
    int rejT = 0;
    int rejH = 0;

    if (st != DHT11_OK) {
        g_dhtFailRun++;
        printf("[DHT11] read error %s (%d in a row)\r\n", Dht11StatusName(st), g_dhtFailRun);
        /* 偶发失败沿用上次滤波值，连续失败才判定传感器故障 */
        return g_dhtEverOk && g_dhtFailRun < AGRI_DHT11_FAIL_LIMIT;
    }
    if (g_dhtFailRun >= AGRI_DHT11_FAIL_LIMIT) {
        /* 故障期间环境可能已经变化，旧窗口里的值不再可信：清空窗口，用恢复后的第一个样本重新起算，
         * 否则新值会被当成异常值连续剔除，读数滞后 3 个采样周期 */
        FilterInit(&g_fTemp, AGRI_TEMP_WINDOW, AGRI_TEMP_MAX_STEP);
        FilterInit(&g_fHum, AGRI_HUM_WINDOW, AGRI_HUM_MAX_STEP);
        printf("[DHT11] recovered, filter restarted\r\n");
    }
    g_dhtFailRun = 0;
    g_dhtEverOk = 1;
    (void)FilterPush(&g_fTemp, d.temperature, &rejT);
    (void)FilterPush(&g_fHum, d.humidity, &rejH);
    if (rejT || rejH) {
        printf("[FILTER] outlier dropped: T=%.1f H=%.1f\r\n", (double)d.temperature, (double)d.humidity);
    }
    return 1;
}

void AgriAppSensorTick(void)
{
    AgriSample in;
    LightData light;
    uint16_t raw = 0;
    uint16_t newAlarm;
    int rej = 0;
    int blinkOn;
    char text[160];

    memset(&in, 0, sizeof(in));

    /* 1. 采集：温湿度每 2s 一次，光照每拍一次 */
    PortMutexLock(g_lock);
    in.dhtOk = g_state.last.dhtOk;
    PortMutexUnlock(g_lock);
    if (g_tick % AGRI_DHT11_EVERY_TICKS == 0U) {
        in.dhtOk = (uint8_t)SampleDht11();
    }
    if (LightReadRaw(&raw) == 0) {
        LightConvert(raw, &light);
        (void)FilterPush(&g_fLight, (float)light.percent, &rej);
        if (rej) {
            printf("[FILTER] light spike dropped: %u%%\r\n", light.percent);
        }
    }
    in.temp = FilterValue(&g_fTemp);
    in.hum = FilterValue(&g_fHum);
    in.light = (uint8_t)(FilterValue(&g_fLight) + 0.5f);
    in.lux = LightMvToLux((uint32_t)((100.0f - FilterValue(&g_fLight)) * LIGHT_VCC_MV / 100.0f));

    /* 2. 按键：切换自动/手动 */
    PortMutexLock(g_lock);
    if (KeyTakePressed()) {
        AgriSetMode(&g_state, g_state.mode == AGRI_MODE_AUTO ? AGRI_MODE_MANUAL : AGRI_MODE_AUTO);
        printf("[KEY] mode -> %s\r\n", AgriModeName(g_state.mode));
    }

    /* 3. 决策 */
    newAlarm = AgriUpdate(&g_state, &in);
    g_pendingEvent |= newAlarm;

    /* 4. 执行：报警灯 1Hz 闪烁（亮 500ms 灭 500ms），蜂鸣器与灯同步，静音时只闪灯 */
    blinkOn = g_state.alarm != 0U && (g_tick % 2U) == 0U;
    ActuatorSetFan(g_state.fanDuty);
    ActuatorSetFill(g_state.fillDuty);
    ActuatorSetAlarm(blinkOn, blinkOn && !g_state.muted);
    DisplayShow(&g_state, CloudIsOnline());

    if (newAlarm != 0U) {
        AgriAlarmText(newAlarm, text, sizeof(text));
        printf("[ALARM] %s  T=%.1f H=%.1f L=%u%%\r\n", text, (double)in.temp, (double)in.hum, in.light);
    }
    if (g_tick % REPORT_EVERY_TICKS == 0U && AgriTextReport(&g_state, text, sizeof(text)) > 0) {
        printf("[DATA] %s\r\n", text);
    }
    PortMutexUnlock(g_lock);
    g_tick++;
}

void AgriAppOnUartLine(const char *line, char *reply, size_t n)
{
    AgriCommand cmd;
    char msg[128];

    if (AgriCmdFromLine(line, &cmd, msg, sizeof(msg)) != 0) {
        (void)snprintf(reply, n, "ERR %s\r\n", msg);
        return;
    }
    PortMutexLock(g_lock);
    if ((cmd.flags & CMD_QUERY) != 0U) {
        (void)AgriTextReport(&g_state, msg, sizeof(msg));
        (void)snprintf(reply, n, "OK %s\r\n", msg);
    } else if (AgriCmdApply(&g_state, &cmd, msg, sizeof(msg)) == 0) {
        (void)snprintf(reply, n, "OK %s\r\n", msg);
    } else {
        (void)snprintf(reply, n, "ERR %s\r\n", msg);
    }
    /* 立即刷新执行器，不必等下一拍 */
    ActuatorSetFan(g_state.fanDuty);
    ActuatorSetFill(g_state.fillDuty);
    PortMutexUnlock(g_lock);
}

int AgriAppBuildTelemetry(char *buf, size_t n)
{
    int len;
    PortMutexLock(g_lock);
    len = AgriJsonTelemetry(&g_state, ++g_seq, buf, n);
    PortMutexUnlock(g_lock);
    return len;
}

int AgriAppPopEvent(char *buf, size_t n)
{
    int len = 0;
    PortMutexLock(g_lock);
    if (g_pendingEvent != 0U) {
        len = AgriJsonEvent(&g_state, g_pendingEvent, buf, n);
        g_pendingEvent = 0;
    }
    PortMutexUnlock(g_lock);
    return len;
}

void AgriAppOnCloudCommand(const char *payload, size_t len, char *ack, size_t n)
{
    AgriCommand cmd;
    char msg[128];
    int ok;

    if (AgriCmdFromJson(payload, len, &cmd, msg, sizeof(msg)) != 0) {
        (void)AgriJsonAck(cmd.id, 0, msg, ack, n);   /* 解析失败也尽量带回 id，方便云端对账 */
        printf("[CLOUD] bad command: %s\r\n", msg);
        return;
    }
    PortMutexLock(g_lock);
    if ((cmd.flags & ~CMD_QUERY) == 0U) {
        ok = AgriTextReport(&g_state, msg, sizeof(msg)) > 0;
    } else {
        ok = AgriCmdApply(&g_state, &cmd, msg, sizeof(msg)) == 0;
    }
    ActuatorSetFan(g_state.fanDuty);
    ActuatorSetFill(g_state.fillDuty);
    PortMutexUnlock(g_lock);
    printf("[CLOUD] cmd id=%d -> %s\r\n", cmd.id, msg);
    (void)AgriJsonAck(cmd.id, ok, msg, ack, n);
}

void AgriAppSnapshot(AgriState *out)
{
    PortMutexLock(g_lock);
    *out = g_state;
    PortMutexUnlock(g_lock);
}
