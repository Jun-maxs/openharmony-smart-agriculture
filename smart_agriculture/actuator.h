/*
 * actuator.h —— 执行器与人机接口：风扇(PWM)、补光灯(PWM)、报警灯、蜂鸣器、按键、OLED
 */
#ifndef ACTUATOR_H
#define ACTUATOR_H

#include <stdint.h>
#include "agri_control.h"

void ActuatorInit(void);
void ActuatorSetFan(uint8_t duty);          /* 0 停转，其余为占空比 % */
void ActuatorSetFill(uint8_t duty);         /* 0 熄灭，其余为占空比 % */
void ActuatorSetAlarm(int ledOn, int beepOn);

/* 按键：中断里只置标志，主循环调用 KeyTakePressed() 取走 */
void KeyInit(void);
int  KeyTakePressed(void);

/* OLED 128x64：4 行显示温湿度、光照、执行器、模式与报警 */
void DisplayInit(void);
void DisplayShow(const AgriState *s, int online);

#endif /* ACTUATOR_H */
