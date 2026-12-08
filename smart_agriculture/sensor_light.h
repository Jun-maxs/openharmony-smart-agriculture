/*
 * sensor_light.h —— 光敏电阻光照传感器（ADC 采集）
 */
#ifndef SENSOR_LIGHT_H
#define SENSOR_LIGHT_H

#include <stdint.h>

#define LIGHT_ADC_FULL_SCALE  4096U   /* 12 位 ADC */
#define LIGHT_ADC_REF_MV      1800U   /* 内部参考电压 1.8V */
#define LIGHT_ADC_DIVIDER     4U      /* 芯片内部 1/4 分压，引脚量程 0~7.2V */
#define LIGHT_VCC_MV          3300U   /* 分压电路供电 */
#define LIGHT_RFIXED_OHM      10000U  /* 分压上拉电阻 10k */
#define LIGHT_R10_OHM         15000U  /* 光敏电阻在 10lux 下的阻值（GL5528 典型值） */
#define LIGHT_GAMMA           0.7f    /* 光敏电阻 γ 值 */

typedef struct {
    uint16_t raw;        /* ADC 原始码值 */
    uint32_t mv;         /* 引脚电压 mV */
    uint8_t  percent;    /* 相对光照强度 0~100%，越亮越大 */
    uint32_t lux;        /* 估算照度 lux */
} LightData;

/* ---- 与硬件无关的换算，可单元测试 ---- */
uint32_t LightRawToMv(uint16_t raw);
uint8_t  LightMvToPercent(uint32_t mv);
uint32_t LightMvToLux(uint32_t mv);
void     LightConvert(uint16_t raw, LightData *out);

/* ---- 硬件读取 ---- */
void LightInit(void);
int  LightReadRaw(uint16_t *raw);   /* 成功返回 0 */

#endif /* SENSOR_LIGHT_H */
