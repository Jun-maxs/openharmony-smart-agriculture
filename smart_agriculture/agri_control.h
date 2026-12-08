/*
 * agri_control.h —— 控制决策：阈值判断、回差控制、手动/自动模式、报警
 * 本模块只做计算，不碰硬件，输出由 actuator 模块执行。
 */
#ifndef AGRI_CONTROL_H
#define AGRI_CONTROL_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    AGRI_MODE_AUTO = 0,     /* 按阈值自动控制 */
    AGRI_MODE_MANUAL = 1    /* 风扇、补光由按键 / 串口 / 云端直接指定 */
} AgriMode;

/* 报警位 */
#define ALM_TEMP_HIGH  0x01U
#define ALM_TEMP_LOW   0x02U
#define ALM_HUM_HIGH   0x04U
#define ALM_HUM_LOW    0x08U
#define ALM_LIGHT_LOW  0x10U
#define ALM_DHT_FAIL   0x20U

typedef struct {
    float   tempHigh;     /* 开启通风 */
    float   tempAlarm;    /* 高温报警 */
    float   tempLow;      /* 低温报警 */
    float   humHigh;      /* 开启除湿通风；+10 为高湿报警 */
    float   humLow;       /* 干燥报警 */
    uint8_t lightLow;     /* 开启补光 */
    uint8_t lightAlarm;   /* 光照不足报警 */
} AgriThreshold;

typedef struct {
    float    temp;        /* 滤波后温度 */
    float    hum;         /* 滤波后湿度 */
    uint8_t  light;       /* 滤波后光照 % */
    uint32_t lux;
    uint8_t  dhtOk;       /* 温湿度数据是否有效 */
} AgriSample;

typedef struct {
    AgriThreshold th;
    AgriMode      mode;
    uint8_t       manualFan;    /* 手动模式下的风扇占空比 */
    uint8_t       manualFill;   /* 手动模式下的补光占空比 */
    uint8_t       fanOn;        /* 自动模式回差状态 */
    uint8_t       fillOn;
    uint8_t       fanDuty;      /* 本拍输出 */
    uint8_t       fillDuty;
    uint8_t       muted;        /* 蜂鸣器静音（报警灯仍闪） */
    uint16_t      alarm;        /* 当前报警位 */
    AgriSample    last;         /* 最近一次输入 */
} AgriState;

void AgriInit(AgriState *s);

/* 每个节拍调用一次：根据样本更新输出与报警，返回本拍新出现的报警位 */
uint16_t AgriUpdate(AgriState *s, const AgriSample *in);

void AgriSetMode(AgriState *s, AgriMode mode);
void AgriSetManual(AgriState *s, int fan, int fill);   /* 传 -1 表示不修改 */
/* 按名字设置阈值：temp_high/temp_alarm/temp_low/hum_high/hum_low/light_low/light_alarm */
int  AgriSetThreshold(AgriState *s, const char *name, float value);

const char *AgriModeName(AgriMode mode);
/* 把报警位翻译成 "TEMP_HIGH|HUM_LOW" 形式，无报警时为 "NONE" */
void AgriAlarmText(uint16_t alarm, char *buf, size_t n);

#endif /* AGRI_CONTROL_H */
