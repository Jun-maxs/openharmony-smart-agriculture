/*
 * light_convert.c —— 光照 ADC 数值换算（与硬件无关）
 *
 * 电路：3.3V —— R固定(10k) —— AO —— 光敏电阻 —— GND
 *   越亮光敏电阻越小，AO 电压越低。
 * 换算链：
 *   1) 引脚电压  V = raw × 1800 × 4 / 4096   (mV)
 *   2) 相对光照  P = (1 - V / 3300) × 100     (%)
 *   3) 光敏阻值  R = R固定 × V / (3300 - V)
 *   4) 照度估算  lux = 10 × (R10 / R)^(1/γ)，GL5528 取 R10 = 15k、γ = 0.7
 */
#include <math.h>
#include "sensor_light.h"

uint32_t LightRawToMv(uint16_t raw)
{
    return (uint32_t)raw * LIGHT_ADC_REF_MV * LIGHT_ADC_DIVIDER / LIGHT_ADC_FULL_SCALE;
}

uint8_t LightMvToPercent(uint32_t mv)
{
    if (mv >= LIGHT_VCC_MV) {
        return 0;
    }
    return (uint8_t)(100U - (mv * 100U + LIGHT_VCC_MV / 2U) / LIGHT_VCC_MV);
}

uint32_t LightMvToLux(uint32_t mv)
{
    float r;
    float lux;
    if (mv == 0U) {
        return 10000U;           /* 光敏电阻近似短路，按强光上限处理 */
    }
    if (mv >= LIGHT_VCC_MV) {
        return 0U;               /* 完全遮光 */
    }
    r = (float)LIGHT_RFIXED_OHM * (float)mv / (float)(LIGHT_VCC_MV - mv);
    lux = 10.0f * powf((float)LIGHT_R10_OHM / r, 1.0f / LIGHT_GAMMA);
    if (lux > 10000.0f) {
        lux = 10000.0f;
    }
    return (uint32_t)(lux + 0.5f);
}

void LightConvert(uint16_t raw, LightData *out)
{
    out->raw = raw;
    out->mv = LightRawToMv(raw);
    out->percent = LightMvToPercent(out->mv);
    out->lux = LightMvToLux(out->mv);
}
