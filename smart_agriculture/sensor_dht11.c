/*
 * sensor_dht11.c —— DHT11 单总线驱动（Hi3861 板端）
 *
 * 时序（主机视角）：
 *   1. 起始信号：主机把 DATA 拉低 >= 18ms（这里取 20ms），再释放为高并等待 20~40us；
 *   2. 响应信号：DHT11 拉低 80us，再拉高 80us，表示准备发送；
 *   3. 数据位：每 bit 先 50us 低电平，随后高电平 26~28us 表示 0、70us 表示 1；
 *   4. 40bit 发送完毕，DHT11 拉低 50us 后释放总线。
 * 读数据位时测量高电平持续时间，用 hi_get_us() 取微秒时间戳。
 * 读取过程约 4ms，期间关中断，避免任务切换把高电平“拉长”导致 0 被误判成 1。
 */
#include <stdio.h>
#include "iot_gpio.h"
#include "hi_io.h"
#include "hi_time.h"
#include "hi_isr.h"
#include "cmsis_os2.h"
#include "agri_config.h"
#include "sensor_dht11.h"

#define DHT11_START_LOW_MS     20U    /* 起始信号低电平时间 */
#define DHT11_RELEASE_US       30U    /* 释放总线后等待时间 */
#define DHT11_LEVEL_TIMEOUT_US 100U   /* 任何一个电平都不应超过 100us */

/* 等待总线变成 level，返回等待的微秒数；超时返回 -1 */
static int WaitLevel(IotGpioValue level, uint32_t timeoutUs)
{
    IotGpioValue v;
    hi_u64 start = hi_get_us();
    for (;;) {
        IoTGpioGetInputVal(AGRI_PIN_DHT11, &v);
        if (v == level) {
            return (int)(hi_get_us() - start);
        }
        if (hi_get_us() - start > timeoutUs) {
            return -1;
        }
    }
}

void Dht11Init(void)
{
    IoTGpioInit(AGRI_PIN_DHT11);
    hi_io_set_func(HI_IO_NAME_GPIO_7, HI_IO_FUNC_GPIO_7_GPIO);
    hi_io_set_pull(HI_IO_NAME_GPIO_7, HI_IO_PULL_UP);   /* 空闲时总线保持高电平 */
    IoTGpioSetDir(AGRI_PIN_DHT11, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(AGRI_PIN_DHT11, IOT_GPIO_VALUE1);
}

Dht11Status Dht11Read(Dht11Data *out)
{
    uint8_t raw[5] = {0};
    uint32_t i;
    int highUs;
    hi_u32 irq;

    /* 1. 起始信号：拉低 20ms。这段时间允许调度，用 osDelay 让出 CPU */
    IoTGpioSetDir(AGRI_PIN_DHT11, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(AGRI_PIN_DHT11, IOT_GPIO_VALUE0);
    osDelay(DHT11_START_LOW_MS / 10U);                    /* 本工程 1 tick = 10ms */

    irq = hi_int_lock();                                  /* 以下 4ms 对时序敏感 */
    IoTGpioSetOutputVal(AGRI_PIN_DHT11, IOT_GPIO_VALUE1);
    hi_udelay(DHT11_RELEASE_US);
    IoTGpioSetDir(AGRI_PIN_DHT11, IOT_GPIO_DIR_IN);

    /* 2. 响应信号：低 80us -> 高 80us -> 进入第一个数据位的低电平 */
    if (WaitLevel(IOT_GPIO_VALUE0, DHT11_LEVEL_TIMEOUT_US) < 0 ||
        WaitLevel(IOT_GPIO_VALUE1, DHT11_LEVEL_TIMEOUT_US) < 0 ||
        WaitLevel(IOT_GPIO_VALUE0, DHT11_LEVEL_TIMEOUT_US) < 0) {
        hi_int_restore(irq);
        return DHT11_ERR_NO_RESPONSE;
    }

    /* 3. 40 个数据位：等 50us 低电平结束，再测高电平宽度 */
    for (i = 0; i < 40U; i++) {
        if (WaitLevel(IOT_GPIO_VALUE1, DHT11_LEVEL_TIMEOUT_US) < 0) {
            hi_int_restore(irq);
            return DHT11_ERR_TIMEOUT;
        }
        highUs = WaitLevel(IOT_GPIO_VALUE0, DHT11_LEVEL_TIMEOUT_US);
        if (highUs < 0) {
            hi_int_restore(irq);
            return DHT11_ERR_TIMEOUT;
        }
        raw[i / 8U] = (uint8_t)((raw[i / 8U] << 1) | Dht11BitFromHighUs((uint32_t)highUs));
    }
    hi_int_restore(irq);

    /* 4. 释放总线，恢复输出高电平，为下一次读取做准备 */
    IoTGpioSetDir(AGRI_PIN_DHT11, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(AGRI_PIN_DHT11, IOT_GPIO_VALUE1);

    return Dht11Decode(raw, out);
}
