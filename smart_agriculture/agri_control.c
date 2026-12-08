/*
 * agri_control.c —— 控制决策
 *
 * 自动模式规则（全部带回差，防止阈值附近风扇、补光灯来回开关）：
 *   通风：温度 >= tempHigh 或 湿度 >= humHigh 时开启；
 *         温度 <= tempHigh-1 且 湿度 <= humHigh-5 时关闭。
 *         占空比随温度升高：40% + (温度-tempHigh) × 12%，封顶 100%；只因湿度开启时取 60%。
 *   补光：光照 < lightLow 时开启，光照 >= lightLow+10 时关闭；
 *         占空比按缺光程度：20% + (lightLow+10-光照) × 3%，封顶 100%。
 * 报警规则（手动模式下同样生效，保证安全）：
 *   温度 >= tempAlarm 高温；温度 < tempLow 低温；湿度 >= humHigh+10 高湿；湿度 < humLow 干燥；
 *   光照 < lightAlarm 光照不足；DHT11 连续失败 传感器故障。
 */
#include <string.h>
#include <stdio.h>
#include "agri_config.h"
#include "agri_control.h"

#define FAN_TEMP_HYST   1.0f
#define FAN_HUM_HYST    5.0f
#define FILL_HYST       10
#define HUM_ALARM_OVER  10.0f

static uint8_t ClampDuty(int v)
{
    if (v < 0) {
        return 0;
    }
    if (v > 100) {
        return 100;
    }
    return (uint8_t)v;
}

void AgriInit(AgriState *s)
{
    memset(s, 0, sizeof(*s));
    s->th.tempHigh = AGRI_DEF_TEMP_HIGH;
    s->th.tempAlarm = AGRI_DEF_TEMP_ALARM;
    s->th.tempLow = AGRI_DEF_TEMP_LOW;
    s->th.humHigh = AGRI_DEF_HUM_HIGH;
    s->th.humLow = AGRI_DEF_HUM_LOW;
    s->th.lightLow = AGRI_DEF_LIGHT_LOW;
    s->th.lightAlarm = AGRI_DEF_LIGHT_ALARM;
    s->mode = AGRI_MODE_AUTO;
}

static void AutoFan(AgriState *s, const AgriSample *in)
{
    int hot;
    int wet;
    if (!in->dhtOk) {
        return;                         /* 温湿度无效时保持原状态，不盲目动作 */
    }
    hot = in->temp >= s->th.tempHigh;
    wet = in->hum >= s->th.humHigh;
    if (hot || wet) {
        s->fanOn = 1;
    } else if (in->temp <= s->th.tempHigh - FAN_TEMP_HYST && in->hum <= s->th.humHigh - FAN_HUM_HYST) {
        s->fanOn = 0;
    }

    if (!s->fanOn) {
        s->fanDuty = 0;
    } else if (in->temp >= s->th.tempHigh) {
        s->fanDuty = ClampDuty(AGRI_FAN_MIN_DUTY + (int)((in->temp - s->th.tempHigh) * 12.0f));
    } else {
        s->fanDuty = 60;                /* 只因湿度开启或处于回差区间 */
    }
}

static void AutoFill(AgriState *s, const AgriSample *in)
{
    int target = (int)s->th.lightLow + FILL_HYST;
    if (in->light < s->th.lightLow) {
        s->fillOn = 1;
    } else if (in->light >= target) {
        s->fillOn = 0;
    }
    if (s->fillOn) {
        s->fillDuty = ClampDuty(20 + (target - (int)in->light) * 3);
    } else {
        s->fillDuty = 0;
    }
}

static uint16_t CalcAlarm(const AgriState *s, const AgriSample *in)
{
    uint16_t a = 0;
    if (!in->dhtOk) {
        a |= ALM_DHT_FAIL;
    } else {
        if (in->temp >= s->th.tempAlarm) {
            a |= ALM_TEMP_HIGH;
        }
        if (in->temp < s->th.tempLow) {
            a |= ALM_TEMP_LOW;
        }
        if (in->hum >= s->th.humHigh + HUM_ALARM_OVER) {
            a |= ALM_HUM_HIGH;
        }
        if (in->hum < s->th.humLow) {
            a |= ALM_HUM_LOW;
        }
    }
    if (in->light < s->th.lightAlarm) {
        a |= ALM_LIGHT_LOW;
    }
    return a;
}

uint16_t AgriUpdate(AgriState *s, const AgriSample *in)
{
    uint16_t old = s->alarm;
    s->last = *in;

    if (s->mode == AGRI_MODE_AUTO) {
        AutoFan(s, in);
        AutoFill(s, in);
    } else {
        s->fanDuty = s->manualFan;
        s->fillDuty = s->manualFill;
    }

    s->alarm = CalcAlarm(s, in);
    if (s->alarm == 0) {
        s->muted = 0;                   /* 报警解除后自动取消静音，下次报警重新鸣响 */
    }
    return (uint16_t)(s->alarm & (uint16_t)~old);
}

void AgriSetMode(AgriState *s, AgriMode mode)
{
    if (mode == AGRI_MODE_MANUAL && s->mode != AGRI_MODE_MANUAL) {
        /* 切到手动时沿用当前输出，避免设备突然停转或熄灭 */
        s->manualFan = s->fanDuty;
        s->manualFill = s->fillDuty;
    }
    if (mode == AGRI_MODE_AUTO) {
        s->fanOn = s->fanDuty > 0;
        s->fillOn = s->fillDuty > 0;
    }
    s->mode = mode;
}

void AgriSetManual(AgriState *s, int fan, int fill)
{
    if (fan >= 0) {
        s->manualFan = ClampDuty(fan);
    }
    if (fill >= 0) {
        s->manualFill = ClampDuty(fill);
    }
    /* 手动设定立即生效，不必等下一拍 */
    if (s->mode == AGRI_MODE_MANUAL) {
        s->fanDuty = s->manualFan;
        s->fillDuty = s->manualFill;
    }
}

int AgriSetThreshold(AgriState *s, const char *name, float value)
{
    if (strcmp(name, "temp_high") == 0 && value > 0.0f && value < 50.0f) {
        s->th.tempHigh = value;
    } else if (strcmp(name, "temp_alarm") == 0 && value > 0.0f && value <= 60.0f) {
        s->th.tempAlarm = value;
    } else if (strcmp(name, "temp_low") == 0 && value >= -20.0f && value < 30.0f) {
        s->th.tempLow = value;
    } else if (strcmp(name, "hum_high") == 0 && value > 20.0f && value <= 90.0f) {
        s->th.humHigh = value;
    } else if (strcmp(name, "hum_low") == 0 && value >= 0.0f && value < 80.0f) {
        s->th.humLow = value;
    } else if (strcmp(name, "light_low") == 0 && value >= 0.0f && value <= 90.0f) {
        s->th.lightLow = (uint8_t)value;
    } else if (strcmp(name, "light_alarm") == 0 && value >= 0.0f && value <= 90.0f) {
        s->th.lightAlarm = (uint8_t)value;
    } else {
        return -1;
    }
    return 0;
}

const char *AgriModeName(AgriMode mode)
{
    return mode == AGRI_MODE_MANUAL ? "manual" : "auto";
}

void AgriAlarmText(uint16_t alarm, char *buf, size_t n)
{
    static const struct {
        uint16_t bit;
        const char *name;
    } kNames[] = {
        {ALM_TEMP_HIGH, "TEMP_HIGH"}, {ALM_TEMP_LOW, "TEMP_LOW"}, {ALM_HUM_HIGH, "HUM_HIGH"},
        {ALM_HUM_LOW, "HUM_LOW"},     {ALM_LIGHT_LOW, "LIGHT_LOW"}, {ALM_DHT_FAIL, "DHT_FAIL"},
    };
    size_t i;
    size_t used = 0;

    if (n == 0) {
        return;
    }
    buf[0] = '\0';
    if (alarm == 0) {
        (void)snprintf(buf, n, "NONE");
        return;
    }
    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if ((alarm & kNames[i].bit) != 0U && used < n) {
            int w = snprintf(buf + used, n - used, "%s%s", used ? "|" : "", kNames[i].name);
            if (w < 0) {
                return;
            }
            used += (size_t)w;
        }
    }
}
