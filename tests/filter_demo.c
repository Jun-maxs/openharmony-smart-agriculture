/*
 * filter_demo.c —— 滤波参数对比：同一段带噪声和尖峰的温度序列，分别用 N=3/5/10 滤波
 * 输出 CSV：t,raw,n3,n5,n10,n5_noreject   （make filter-demo）
 */
#include <math.h>
#include <stdio.h>
#include "data_filter.h"

static unsigned int g_seed = 20261208U;

static double Noise(void)
{
    g_seed = g_seed * 1103515245U + 12345U;
    return ((double)((g_seed >> 8) & 0xFFFFU) / 32768.0) - 1.0;
}

int main(void)
{
    MovingAvgFilter f3;
    MovingAvgFilter f5;
    MovingAvgFilter f10;
    MovingAvgFilter f5n;
    int i;

    FilterInit(&f3, 3, 5.0f);
    FilterInit(&f5, 5, 5.0f);
    FilterInit(&f10, 10, 5.0f);
    FilterInit(&f5n, 5, 0.0f);
    printf("t,raw,n3,n5,n10,n5_noreject\n");
    for (i = 0; i < 90; i++) {
        double t = i * 2.0;                     /* DHT11 每 2s 一个样本 */
        double truth = t < 60.0 ? 26.0 : (t < 100.0 ? 26.0 + (t - 60.0) * 0.2 : 34.0);
        double raw = truth + Noise() * 0.8;
        if (i == 12 || i == 41 || i == 70) {
            raw = truth + 14.0;                 /* 偶发错帧 */
        }
        printf("%.0f,%.2f,%.2f,%.2f,%.2f,%.2f\n", t, raw, FilterPush(&f3, (float)raw, NULL),
               FilterPush(&f5, (float)raw, NULL), FilterPush(&f10, (float)raw, NULL),
               FilterPush(&f5n, (float)raw, NULL));
    }
    return 0;
}
