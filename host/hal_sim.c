/*
 * hal_sim.c —— 电脑仿真用的硬件层：按剧本生成传感器数据，记录执行器输出
 *
 * 剧本（t 为启动后的秒数）：
 *   温度  0~20s 26.5°C，20~40s 升到 36°C，40~55s 保持，55~75s 回落到 27.5°C
 *   湿度  62%RH，25~35s 升到 84%，45~60s 回落到 65%
 *   光照  72%，30~48s 遮光降到 12%
 *   干扰  t=5 光照尖峰，t=8 湿度尖峰，t=16 温度尖峰，t=12 校验和错误，t=64~73 DHT11 无响应
 * 每个样本叠加小幅随机噪声，噪声种子固定，结果可复现。
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "actuator.h"
#include "port.h"
#include "sensor_dht11.h"
#include "sensor_light.h"
#include "sim.h"

static uint32_t g_t0 = 0;
static unsigned int g_seed = 6960;
static volatile int g_simKey = 0;
static FILE *g_trace = NULL;

/* 最近一次输出，供轨迹记录 */
static uint8_t g_fan = 0;
static uint8_t g_fill = 0;
static int g_led = 0;
static int g_beep = 0;

double SimSeconds(void)
{
    return (double)(PortMillis() - g_t0) / 1000.0;
}

void SimStart(const char *tracePath)
{
    g_t0 = PortMillis();
    if (tracePath != NULL) {
        g_trace = fopen(tracePath, "w");
        if (g_trace != NULL) {
            fprintf(g_trace, "t,raw_temp,raw_hum,raw_light,temp,hum,light,fan,fill,led,beep,mode,alarm\n");
        }
    }
}

void SimPressKey(void)
{
    g_simKey = 1;
}

/* 均匀分布 [-1, 1) 的伪随机数 */
static double Noise(void)
{
    g_seed = g_seed * 1103515245U + 12345U;
    return ((double)((g_seed >> 8) & 0xFFFFU) / 32768.0) - 1.0;
}

static double Lerp(double t, double t0, double t1, double v0, double v1)
{
    if (t <= t0) {
        return v0;
    }
    if (t >= t1) {
        return v1;
    }
    return v0 + (v1 - v0) * (t - t0) / (t1 - t0);
}

double SimTrueTemp(double t)
{
    if (t < 40.0) {
        return Lerp(t, 20.0, 40.0, 26.5, 36.0);
    }
    return Lerp(t, 55.0, 75.0, 36.0, 27.5);
}

double SimTrueHum(double t)
{
    if (t < 40.0) {
        return Lerp(t, 25.0, 35.0, 62.0, 84.0);
    }
    return Lerp(t, 45.0, 60.0, 84.0, 65.0);
}

double SimTrueLight(double t)
{
    if (t < 30.0) {
        return 72.0;
    }
    if (t < 48.0) {
        return Lerp(t, 30.0, 32.0, 72.0, 12.0);
    }
    return Lerp(t, 48.0, 50.0, 12.0, 72.0);
}

static double g_lastRawT = 0.0;
static double g_lastRawH = 0.0;
static double g_lastRawL = 0.0;

void Dht11Init(void)
{
}

/* 把温湿度编码成 DHT11 的 5 字节帧，再走真实的解码函数 */
static void Encode(double temp, double hum, uint8_t raw[5])
{
    int h10 = (int)lround(hum * 10.0);
    int t10 = (int)lround(fabs(temp) * 10.0);
    raw[0] = (uint8_t)(h10 / 10);
    raw[1] = (uint8_t)(h10 % 10);
    raw[2] = (uint8_t)(t10 / 10);
    raw[3] = (uint8_t)((t10 % 10) | (temp < 0 ? 0x80 : 0));
    raw[4] = (uint8_t)(raw[0] + raw[1] + raw[2] + raw[3]);
}

Dht11Status Dht11Read(Dht11Data *out)
{
    double t = SimSeconds();
    double temp = SimTrueTemp(t) + Noise() * 0.3;
    double hum = SimTrueHum(t) + Noise() * 1.2;
    uint8_t raw[5];

    if (t >= 64.0 && t < 74.0) {
        return DHT11_ERR_NO_RESPONSE;        /* 模拟杜邦线接触不良 */
    }
    if (t >= 8.0 && t < 10.0) {
        hum = 95.0;                          /* 单点湿度尖峰 */
    }
    if (t >= 16.0 && t < 18.0) {
        temp = 45.0;                         /* 单点温度尖峰 */
    }
    Encode(temp, hum, raw);
    if (t >= 12.0 && t < 14.0) {
        raw[4] ^= 0x04U;                     /* 一位翻转，校验和对不上 */
    }
    g_lastRawT = temp;
    g_lastRawH = hum;
    return Dht11Decode(raw, out);
}

void LightInit(void)
{
}

int LightReadRaw(uint16_t *raw)
{
    double t = SimSeconds();
    double p = SimTrueLight(t) + Noise() * 2.0;
    double mv;
    if (t >= 5.0 && t < 5.5) {
        p = 20.0;                            /* 电机启动瞬间的 ADC 尖峰 */
    }
    if (p < 0.0) {
        p = 0.0;
    }
    if (p > 100.0) {
        p = 100.0;
    }
    g_lastRawL = p;
    mv = (1.0 - p / 100.0) * LIGHT_VCC_MV;
    *raw = (uint16_t)lround(mv * LIGHT_ADC_FULL_SCALE / (LIGHT_ADC_REF_MV * LIGHT_ADC_DIVIDER));
    return 0;
}

void ActuatorInit(void)
{
}

void ActuatorSetFan(uint8_t duty)
{
    g_fan = duty;
}

void ActuatorSetFill(uint8_t duty)
{
    g_fill = duty;
}

void ActuatorSetAlarm(int ledOn, int beepOn)
{
    g_led = ledOn;
    g_beep = beepOn;
}

void KeyInit(void)
{
}

int KeyTakePressed(void)
{
    if (g_simKey) {
        g_simKey = 0;
        return 1;
    }
    return 0;
}

static AgriState g_lastShown;

void DisplayInit(void)
{
}

void DisplayShow(const AgriState *s, int online)
{
    (void)online;
    g_lastShown = *s;
    if (g_trace != NULL) {
        fprintf(g_trace, "%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%d,%d,%s,%u\n", SimSeconds(), g_lastRawT,
                g_lastRawH, g_lastRawL, (double)s->last.temp, (double)s->last.hum, s->last.light, g_fan, g_fill,
                g_led, g_beep, AgriModeName(s->mode), s->alarm);
        fflush(g_trace);
    }
}

void SimDumpOled(const char *path, int online)
{
    FILE *f = fopen(path, "w");
    const AgriState *s = &g_lastShown;
    if (f == NULL) {
        return;
    }
    fprintf(f, "%4.1fC  %4.1f%%\n", (double)s->last.temp, (double)s->last.hum);
    fprintf(f, "Light %3u%% %5lulx\n", s->last.light, (unsigned long)s->last.lux);
    fprintf(f, "Fan %3u%% Fill %3u%%\n", s->fanDuty, s->fillDuty);
    fprintf(f, "%-6s %-3s %s\n", s->mode == AGRI_MODE_AUTO ? "AUTO" : "MANUAL", online ? "NET" : "---",
            s->alarm ? "ALARM" : "OK");
    fclose(f);
}
