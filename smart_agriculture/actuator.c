/*
 * actuator.c —— 执行器与人机接口（Hi3861 板端）
 */
#include <stdio.h>
#include "iot_gpio.h"
#include "iot_pwm.h"
#include "hi_io.h"
#include "hi_time.h"
#include "agri_config.h"
#include "actuator.h"
#include "oled_ssd1306.h"

#define PWM_DUTY_LIMIT   99U    /* IoTPwmStart 要求 1 <= duty <= 99，100% 用 99% 代替 */
#define KEY_DEBOUNCE_MS  200U   /* 机械按键抖动约 5~20ms，200ms 内的重复中断都忽略 */

static volatile int g_keyPressed = 0;
static volatile uint32_t g_keyLastMs = 0;

/* 统一的 PWM 输出：0 关闭，其余限制到 1~99 */
static void PwmOut(unsigned int port, uint8_t duty, unsigned int freq)
{
    if (duty == 0U) {
        (void)IoTPwmStop(port);
        return;
    }
    if (duty > PWM_DUTY_LIMIT) {
        duty = PWM_DUTY_LIMIT;
    }
    if (IoTPwmStart(port, duty, freq) != 0U) {
        printf("[PWM] port%u start failed, duty=%u freq=%u\r\n", port, duty, freq);
    }
}

void ActuatorInit(void)
{
    /* 风扇：GPIO8 复用为 PWM1 */
    IoTGpioInit(AGRI_PIN_FAN);
    hi_io_set_func(HI_IO_NAME_GPIO_8, HI_IO_FUNC_GPIO_8_PWM1_OUT);
    IoTGpioSetDir(AGRI_PIN_FAN, IOT_GPIO_DIR_OUT);
    IoTPwmInit(AGRI_PWM_FAN);
    IoTPwmStop(AGRI_PWM_FAN);

    /* 补光灯：GPIO9 复用为 PWM0 */
    IoTGpioInit(AGRI_PIN_FILL_LIGHT);
    hi_io_set_func(HI_IO_NAME_GPIO_9, HI_IO_FUNC_GPIO_9_PWM0_OUT);
    IoTGpioSetDir(AGRI_PIN_FILL_LIGHT, IOT_GPIO_DIR_OUT);
    IoTPwmInit(AGRI_PWM_FILL);
    IoTPwmStop(AGRI_PWM_FILL);

    /* 报警灯、蜂鸣器：普通推挽输出，上电默认关闭 */
    IoTGpioInit(AGRI_PIN_ALARM_LED);
    hi_io_set_func(HI_IO_NAME_GPIO_2, HI_IO_FUNC_GPIO_2_GPIO);
    IoTGpioSetDir(AGRI_PIN_ALARM_LED, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(AGRI_PIN_ALARM_LED, IOT_GPIO_VALUE0);

    IoTGpioInit(AGRI_PIN_BUZZER);
    hi_io_set_func(HI_IO_NAME_GPIO_12, HI_IO_FUNC_GPIO_12_GPIO);
    IoTGpioSetDir(AGRI_PIN_BUZZER, IOT_GPIO_DIR_OUT);
    IoTGpioSetOutputVal(AGRI_PIN_BUZZER, IOT_GPIO_VALUE0);
}

void ActuatorSetFan(uint8_t duty)
{
    PwmOut(AGRI_PWM_FAN, duty, AGRI_FAN_PWM_FREQ);
}

void ActuatorSetFill(uint8_t duty)
{
    PwmOut(AGRI_PWM_FILL, duty, AGRI_FILL_PWM_FREQ);
}

void ActuatorSetAlarm(int ledOn, int beepOn)
{
    IoTGpioSetOutputVal(AGRI_PIN_ALARM_LED, ledOn ? IOT_GPIO_VALUE1 : IOT_GPIO_VALUE0);
    IoTGpioSetOutputVal(AGRI_PIN_BUZZER, beepOn ? IOT_GPIO_VALUE1 : IOT_GPIO_VALUE0);
}

/* 中断服务函数：只做去抖和置标志，不在中断里改控制状态 */
static void KeyIsr(char *arg)
{
    uint32_t now = (uint32_t)hi_get_milli_seconds();
    (void)arg;
    if (now - g_keyLastMs >= KEY_DEBOUNCE_MS) {
        g_keyLastMs = now;
        g_keyPressed = 1;
    }
}

void KeyInit(void)
{
    IoTGpioInit(AGRI_PIN_KEY);
    hi_io_set_func(HI_IO_NAME_GPIO_11, HI_IO_FUNC_GPIO_11_GPIO);
    hi_io_set_pull(HI_IO_NAME_GPIO_11, HI_IO_PULL_UP);   /* 松开为高，按下接地为低 */
    IoTGpioSetDir(AGRI_PIN_KEY, IOT_GPIO_DIR_IN);
    IoTGpioRegisterIsrFunc(AGRI_PIN_KEY, IOT_INT_TYPE_EDGE, IOT_GPIO_EDGE_FALL_LEVEL_LOW, KeyIsr, NULL);
}

int KeyTakePressed(void)
{
    if (g_keyPressed) {
        g_keyPressed = 0;
        return 1;
    }
    return 0;
}

void DisplayInit(void)
{
    (void)OledInit();
    OledFillScreen(0x00);
    OledShowString(0, 0, "Smart Agri 6960", FONT8x16);
    OledShowString(0, 3, "booting...", FONT6x8);
}

void DisplayShow(const AgriState *s, int online)
{
    char line[24];
    /* 第 1 行：温湿度（8x16 大字，最醒目） */
    (void)snprintf(line, sizeof(line), "%4.1fC  %4.1f%%  ", (double)s->last.temp, (double)s->last.hum);
    OledShowString(0, 0, line, FONT8x16);
    /* 第 2 行：光照 */
    (void)snprintf(line, sizeof(line), "Light %3u%% %5lulx ", s->last.light, (unsigned long)s->last.lux);
    OledShowString(0, 3, line, FONT6x8);
    /* 第 3 行：执行器 */
    (void)snprintf(line, sizeof(line), "Fan %3u%% Fill %3u%%", s->fanDuty, s->fillDuty);
    OledShowString(0, 5, line, FONT6x8);
    /* 第 4 行：模式、联网、报警 */
    (void)snprintf(line, sizeof(line), "%-6s %-3s %s    ", s->mode == AGRI_MODE_AUTO ? "AUTO" : "MANUAL",
                   online ? "NET" : "---", s->alarm ? "ALARM" : "OK");
    OledShowString(0, 7, line, FONT6x8);
}
