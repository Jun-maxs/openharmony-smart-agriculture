/*
 * agri_cmd.c —— 指令解析、执行与 JSON 封装
 * JSON 使用 OpenHarmony 自带的 cJSON（//build/lite/config/component/cJSON:cjson_static）。
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "agri_config.h"
#include "agri_cmd.h"

#define WORD_MAX 16

static void CmdReset(AgriCommand *cmd)
{
    memset(cmd, 0, sizeof(*cmd));
    cmd->id = -1;
    cmd->fan = -1;
    cmd->fill = -1;
}

/* 取下一个以空白分隔的单词，转成小写；返回指向剩余部分的指针 */
static const char *NextWord(const char *p, char *word, size_t n)
{
    size_t i = 0;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    while (*p != '\0' && !isspace((unsigned char)*p)) {
        if (i + 1 < n) {
            word[i++] = (char)tolower((unsigned char)*p);
        }
        p++;
    }
    word[i] = '\0';
    return p;
}

/* 解析 0~100 的整数，非法返回 -1 */
static int ParsePercent(const char *s)
{
    char *end = NULL;
    long v;
    if (*s == '\0') {
        return -1;
    }
    v = strtol(s, &end, 10);
    if (*end != '\0' || v < 0 || v > 100) {
        return -1;
    }
    return (int)v;
}

int AgriCmdFromLine(const char *line, AgriCommand *cmd, char *err, size_t n)
{
    char op[WORD_MAX];
    char a1[WORD_MAX];
    char a2[WORD_MAX];
    const char *p;

    CmdReset(cmd);
    p = NextWord(line, op, sizeof(op));
    p = NextWord(p, a1, sizeof(a1));
    (void)NextWord(p, a2, sizeof(a2));

    if (strcmp(op, "get") == 0) {
        cmd->flags = CMD_QUERY;
    } else if (strcmp(op, "help") == 0) {
        cmd->flags = CMD_HELP;
    } else if (strcmp(op, "mute") == 0) {
        cmd->flags = CMD_MUTE;
    } else if (strcmp(op, "mode") == 0) {
        if (strcmp(a1, "auto") == 0) {
            cmd->mode = AGRI_MODE_AUTO;
        } else if (strcmp(a1, "manual") == 0) {
            cmd->mode = AGRI_MODE_MANUAL;
        } else {
            (void)snprintf(err, n, "mode must be AUTO or MANUAL");
            return -1;
        }
        cmd->flags = CMD_HAS_MODE;
    } else if (strcmp(op, "fan") == 0 || strcmp(op, "light") == 0) {
        int v = ParsePercent(a1);
        if (v < 0) {
            (void)snprintf(err, n, "%s value must be 0-100", op);
            return -1;
        }
        if (op[0] == 'f') {
            cmd->fan = v;
            cmd->flags = CMD_HAS_FAN;
        } else {
            cmd->fill = v;
            cmd->flags = CMD_HAS_FILL;
        }
    } else if (strcmp(op, "th") == 0) {
        char *end = NULL;
        if (a1[0] == '\0' || a2[0] == '\0') {
            (void)snprintf(err, n, "usage: TH <name> <value>");
            return -1;
        }
        cmd->thValue = strtof(a2, &end);
        if (*end != '\0') {
            (void)snprintf(err, n, "bad number '%s'", a2);
            return -1;
        }
        (void)snprintf(cmd->thName, sizeof(cmd->thName), "%s", a1);
        cmd->flags = CMD_HAS_TH;
    } else if (op[0] == '\0') {
        (void)snprintf(err, n, "empty line");
        return -1;
    } else {
        (void)snprintf(err, n, "unknown command '%s', send HELP", op);
        return -1;
    }
    return 0;
}

int AgriCmdFromJson(const char *json, size_t len, AgriCommand *cmd, char *err, size_t n)
{
    cJSON *root;
    cJSON *item;

    CmdReset(cmd);
    root = cJSON_ParseWithLength(json, len);
    if (root == NULL || !cJSON_IsObject(root)) {
        (void)snprintf(err, n, "invalid json");
        cJSON_Delete(root);
        return -1;
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "id");
    if (cJSON_IsNumber(item)) {
        cmd->id = item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "mode");
    if (cJSON_IsString(item)) {
        if (strcmp(item->valuestring, "auto") == 0) {
            cmd->mode = AGRI_MODE_AUTO;
        } else if (strcmp(item->valuestring, "manual") == 0) {
            cmd->mode = AGRI_MODE_MANUAL;
        } else {
            (void)snprintf(err, n, "mode must be auto or manual");
            cJSON_Delete(root);
            return -1;
        }
        cmd->flags |= CMD_HAS_MODE;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "fan");
    if (cJSON_IsNumber(item)) {
        if (item->valueint < 0 || item->valueint > 100) {
            (void)snprintf(err, n, "fan must be 0-100");
            cJSON_Delete(root);
            return -1;
        }
        cmd->fan = item->valueint;
        cmd->flags |= CMD_HAS_FAN;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "fill");
    if (cJSON_IsNumber(item)) {
        if (item->valueint < 0 || item->valueint > 100) {
            (void)snprintf(err, n, "fill must be 0-100");
            cJSON_Delete(root);
            return -1;
        }
        cmd->fill = item->valueint;
        cmd->flags |= CMD_HAS_FILL;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "th");
    if (cJSON_IsObject(item)) {
        cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
        cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "value");
        if (!cJSON_IsString(name) || !cJSON_IsNumber(value)) {
            (void)snprintf(err, n, "th needs name and value");
            cJSON_Delete(root);
            return -1;
        }
        (void)snprintf(cmd->thName, sizeof(cmd->thName), "%s", name->valuestring);
        cmd->thValue = (float)value->valuedouble;
        cmd->flags |= CMD_HAS_TH;
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "mute"))) {
        cmd->flags |= CMD_MUTE;
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "get"))) {
        cmd->flags |= CMD_QUERY;
    }
    cJSON_Delete(root);

    if (cmd->flags == 0) {
        (void)snprintf(err, n, "no known field");
        return -1;
    }
    return 0;
}

int AgriCmdApply(AgriState *s, const AgriCommand *cmd, char *msg, size_t n)
{
    if ((cmd->flags & CMD_HELP) != 0U) {
        (void)snprintf(msg, n, "GET | MODE AUTO/MANUAL | FAN 0-100 | LIGHT 0-100 | TH <name> <v> | MUTE");
        return 0;
    }
    if ((cmd->flags & CMD_HAS_TH) != 0U) {
        if (AgriSetThreshold(s, cmd->thName, cmd->thValue) != 0) {
            (void)snprintf(msg, n, "bad threshold %s=%.1f", cmd->thName, (double)cmd->thValue);
            return -1;
        }
    }
    if ((cmd->flags & CMD_HAS_MODE) != 0U) {
        AgriSetMode(s, cmd->mode);
    }
    if ((cmd->flags & (CMD_HAS_FAN | CMD_HAS_FILL)) != 0U) {
        /* 直接指定执行器时自动进入手动模式，否则下一拍就会被自动规则覆盖 */
        if (!((cmd->flags & CMD_HAS_MODE) != 0U && cmd->mode == AGRI_MODE_AUTO)) {
            AgriSetMode(s, AGRI_MODE_MANUAL);
        }
        AgriSetManual(s, cmd->fan, cmd->fill);
    }
    if ((cmd->flags & CMD_MUTE) != 0U) {
        s->muted = 1;
    }
    if ((cmd->flags & CMD_HAS_TH) != 0U) {
        (void)snprintf(msg, n, "%s=%.1f mode=%s fan=%u%% fill=%u%%", cmd->thName, (double)cmd->thValue,
                       AgriModeName(s->mode), s->fanDuty, s->fillDuty);
    } else {
        (void)snprintf(msg, n, "mode=%s fan=%u%% fill=%u%%%s", AgriModeName(s->mode), s->fanDuty, s->fillDuty,
                       s->muted ? " beep=muted" : "");
    }
    return 0;
}

int AgriJsonTelemetry(const AgriState *s, unsigned int seq, char *buf, size_t n)
{
    char alarmText[64];
    int w;
    AgriAlarmText(s->alarm, alarmText, sizeof(alarmText));
    /* 字段少、格式固定，直接 snprintf 比 cJSON 建树省内存 */
    w = snprintf(buf, n,
                 "{\"dev\":\"%s\",\"seq\":%u,\"temp\":%.1f,\"hum\":%.1f,\"light\":%u,\"lux\":%lu,"
                 "\"fan\":%u,\"fill\":%u,\"mode\":\"%s\",\"alarm\":\"%s\"}",
                 AGRI_DEVICE_ID, seq, (double)s->last.temp, (double)s->last.hum, s->last.light,
                 (unsigned long)s->last.lux, s->fanDuty, s->fillDuty, AgriModeName(s->mode), alarmText);
    return (w < 0 || (size_t)w >= n) ? -1 : w;
}

int AgriJsonEvent(const AgriState *s, uint16_t newAlarm, char *buf, size_t n)
{
    char alarmText[64];
    int w;
    AgriAlarmText(newAlarm, alarmText, sizeof(alarmText));
    w = snprintf(buf, n, "{\"dev\":\"%s\",\"event\":\"%s\",\"temp\":%.1f,\"hum\":%.1f,\"light\":%u}",
                 AGRI_DEVICE_ID, alarmText, (double)s->last.temp, (double)s->last.hum, s->last.light);
    return (w < 0 || (size_t)w >= n) ? -1 : w;
}

int AgriJsonAck(int id, int ok, const char *msg, char *buf, size_t n)
{
    cJSON *root = cJSON_CreateObject();
    int ret = -1;
    if (root == NULL) {
        return -1;
    }
    (void)cJSON_AddNumberToObject(root, "id", id);
    (void)cJSON_AddStringToObject(root, "result", ok ? "ok" : "error");
    (void)cJSON_AddStringToObject(root, "msg", msg);
    if (cJSON_PrintPreallocated(root, buf, (int)n, 0)) {
        ret = (int)strlen(buf);
    }
    cJSON_Delete(root);
    return ret;
}

int AgriTextReport(const AgriState *s, char *buf, size_t n)
{
    char alarmText[64];
    int w;
    AgriAlarmText(s->alarm, alarmText, sizeof(alarmText));
    w = snprintf(buf, n, "T=%.1fC H=%.1f%% L=%u%%(%lulx) FAN=%u%% FILL=%u%% MODE=%s ALARM=%s",
                 (double)s->last.temp, (double)s->last.hum, s->last.light, (unsigned long)s->last.lux,
                 s->fanDuty, s->fillDuty, AgriModeName(s->mode), alarmText);
    return (w < 0 || (size_t)w >= n) ? -1 : w;
}
