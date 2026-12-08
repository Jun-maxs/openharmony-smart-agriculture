/*
 * agri_cmd.h —— 控制指令：串口文本指令与云端 JSON 指令统一成同一个结构再执行
 */
#ifndef AGRI_CMD_H
#define AGRI_CMD_H

#include <stddef.h>
#include "agri_control.h"

#define CMD_HAS_MODE   0x01U
#define CMD_HAS_FAN    0x02U
#define CMD_HAS_FILL   0x04U
#define CMD_HAS_TH     0x08U
#define CMD_QUERY      0x10U
#define CMD_HELP       0x20U
#define CMD_MUTE       0x40U

typedef struct {
    unsigned int flags;
    int          id;          /* 云端指令编号，回执时原样带回；串口指令为 -1 */
    AgriMode     mode;
    int          fan;
    int          fill;
    char         thName[16];
    float        thValue;
} AgriCommand;

/*
 * 串口文本协议（一行一条，以 \r\n 结尾，不区分大小写）：
 *   GET                     查询当前数据
 *   MODE AUTO|MANUAL        切换模式
 *   FAN <0-100>             设置风扇占空比（自动切到手动）
 *   LIGHT <0-100>           设置补光占空比（自动切到手动）
 *   TH <名称> <数值>         修改阈值，如 TH temp_high 28
 *   MUTE                    报警静音
 *   HELP                    列出指令
 * 返回 0 解析成功，-1 格式错误（err 里写原因）
 */
int AgriCmdFromLine(const char *line, AgriCommand *cmd, char *err, size_t n);

/*
 * 云端 JSON 指令，字段都可选：
 *   {"id":17,"mode":"manual","fan":60,"fill":40,"th":{"name":"temp_high","value":28},"mute":true}
 */
int AgriCmdFromJson(const char *json, size_t len, AgriCommand *cmd, char *err, size_t n);

/* 执行指令，执行结果写入 msg；返回 0 成功 */
int AgriCmdApply(AgriState *s, const AgriCommand *cmd, char *msg, size_t n);

/* 生成数据上报 JSON，返回写入长度，失败返回 -1 */
int AgriJsonTelemetry(const AgriState *s, unsigned int seq, char *buf, size_t n);
/* 生成报警事件 JSON */
int AgriJsonEvent(const AgriState *s, uint16_t newAlarm, char *buf, size_t n);
/* 生成指令回执 JSON */
int AgriJsonAck(int id, int ok, const char *msg, char *buf, size_t n);
/* 串口上的一行数据报文 */
int AgriTextReport(const AgriState *s, char *buf, size_t n);

#endif /* AGRI_CMD_H */
