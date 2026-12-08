/*
 * sensor_light.c —— 光照传感器 ADC 采集（Hi3861 板端）
 */
#include <stdio.h>
#include "iot_gpio.h"
#include "hi_io.h"
#include "hi_adc.h"
#include "agri_config.h"
#include "sensor_light.h"

#define LIGHT_OVERSAMPLE 4U   /* 每次读取连续采 4 次取平均，压低 ADC 量化噪声 */

void LightInit(void)
{
    IoTGpioInit(AGRI_PIN_LIGHT_ADC);
    hi_io_set_func(HI_IO_NAME_GPIO_5, HI_IO_FUNC_GPIO_5_GPIO);
    hi_io_set_pull(HI_IO_NAME_GPIO_5, HI_IO_PULL_NONE);   /* 模拟输入不能带上拉，否则抬高电压 */
    IoTGpioSetDir(AGRI_PIN_LIGHT_ADC, IOT_GPIO_DIR_IN);
}

int LightReadRaw(uint16_t *raw)
{
    uint32_t sum = 0;
    uint32_t i;
    hi_u16 data = 0;

    for (i = 0; i < LIGHT_OVERSAMPLE; i++) {
        /* HI_ADC_EQU_MODEL_4：硬件内部再做 4 次平均；最后一个参数是采样前延时 */
        if (hi_adc_read((hi_adc_channel_index)AGRI_LIGHT_ADC_CH, &data,
                        HI_ADC_EQU_MODEL_4, HI_ADC_CUR_BAIS_DEFAULT, 0) != HI_ERR_SUCCESS) {
            printf("[LIGHT] adc read failed\r\n");
            return -1;
        }
        sum += data;
    }
    *raw = (uint16_t)(sum / LIGHT_OVERSAMPLE);
    return 0;
}
