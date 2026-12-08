/*
 * agri_config.h —— 智慧农业环境监测与设备控制系统：全局配置
 *
 * 所有引脚、阈值、周期、网络参数集中放在这里，换接线或换平台只改本文件。
 * 硬件平台：讯方鸿蒙实验箱 HI_MODULE 槽位（Hi3861V100，OpenHarmony LiteOS-M）
 */
#ifndef AGRI_CONFIG_H
#define AGRI_CONFIG_H

/* ======================= 引脚分配 ======================= */
/* 编号即 Hi3861 的 GPIO 编号，复用功能见 doc 附录 6.4 IO 复用关系表 */
#define AGRI_PIN_LIGHT_ADC     5    /* 光照传感器模拟输出 AO -> GPIO5 / ADC2 */
#define AGRI_LIGHT_ADC_CH      2    /* HI_ADC_CHANNEL_2 */
#define AGRI_PIN_DHT11         7    /* DHT11 单总线 DATA，外接 4.7k 上拉 */
#define AGRI_PIN_FAN           8    /* 通风电机，复用为 PWM1_OUT */
#define AGRI_PWM_FAN           1    /* PWM 通道 1 */
#define AGRI_PIN_FILL_LIGHT    9    /* 补光灯，复用为 PWM0_OUT */
#define AGRI_PWM_FILL          0    /* PWM 通道 0 */
#define AGRI_PIN_ALARM_LED     2    /* 报警指示灯，高电平点亮 */
#define AGRI_PIN_BUZZER        12   /* 有源蜂鸣器，高电平鸣响 */
#define AGRI_PIN_KEY           11   /* 模式切换按键，按下为低电平 */
#define AGRI_UART_ID           1    /* 上位机串口 UART1：GPIO0=TX，GPIO1=RX */
#define AGRI_UART_BAUD         115200

/* ======================= PWM 参数 ======================= */
/* Hi3861 PWM 时钟 160MHz，分频值 160M/freq 不能超过 0xFFFF，所以频率必须 >= 2442Hz */
#define AGRI_FAN_PWM_FREQ      10000   /* 10kHz：高于人耳敏感区，电机不啸叫 */
#define AGRI_FILL_PWM_FREQ     5000    /* 5kHz：LED 调光无可见频闪 */
#define AGRI_FAN_MIN_DUTY      40      /* 低于 40% 电机起转力矩不够，只嗡嗡响 */

/* ======================= 采样周期 ======================= */
#define AGRI_TICK_MS           500     /* 主循环节拍 */
#define AGRI_DHT11_EVERY_TICKS 4       /* DHT11 每 4 拍（2s）读一次，手册要求间隔 >= 1s */
#define AGRI_TELEMETRY_MS      5000    /* 云端上报周期 */

/* ======================= 滤波参数 ======================= */
#define AGRI_TEMP_WINDOW       5       /* 温度滑动窗口：5 x 2s = 10s */
#define AGRI_HUM_WINDOW        5
#define AGRI_LIGHT_WINDOW      8       /* 光照滑动窗口：8 x 0.5s = 4s */
#define AGRI_TEMP_MAX_STEP     5.0f    /* 与均值相差超过 5°C 视为异常值 */
#define AGRI_HUM_MAX_STEP      15.0f
#define AGRI_LIGHT_MAX_STEP    25.0f
#define AGRI_DHT11_FAIL_LIMIT  3       /* 连续 3 次读失败才报传感器故障 */

/* ======================= 默认阈值 ======================= */
#define AGRI_DEF_TEMP_HIGH     30.0f   /* 超过开启通风 */
#define AGRI_DEF_TEMP_ALARM    35.0f   /* 超过声光报警 */
#define AGRI_DEF_TEMP_LOW      10.0f   /* 低于声光报警 */
#define AGRI_DEF_HUM_HIGH      80.0f   /* 超过开启通风除湿 */
#define AGRI_DEF_HUM_LOW       30.0f   /* 低于声光报警（过于干燥） */
#define AGRI_DEF_LIGHT_LOW     30      /* 光照低于 30% 开启补光 */
#define AGRI_DEF_LIGHT_ALARM   15      /* 补光后仍低于 15% 报警 */

/* ======================= 网络参数 ======================= */
#ifndef AGRI_WIFI_SSID
#define AGRI_WIFI_SSID         "Agri-AP"        /* 必须是 2.4GHz 热点 */
#endif
#ifndef AGRI_WIFI_PWD
#define AGRI_WIFI_PWD          "12345678"
#endif
#ifndef AGRI_MQTT_URI
#define AGRI_MQTT_URI          "tcp://broker.hivemq.com:1883"
#endif
#define AGRI_DEVICE_ID         "agri-6960"      /* 设备编号，也是主题中间段 */
#define AGRI_MQTT_KEEPALIVE    60               /* 心跳 60s，broker 1.5 倍无报文判离线 */
#define AGRI_RECONNECT_MIN_MS  1000             /* 断线重连退避：1s 起，每次翻倍 */
#define AGRI_RECONNECT_MAX_MS  32000            /* 最长 32s */

/* 主题规划：agri/<设备编号>/<用途> */
#define AGRI_TOPIC_PREFIX      "agri/" AGRI_DEVICE_ID
#define AGRI_TOPIC_TELEMETRY   AGRI_TOPIC_PREFIX "/telemetry"   /* 上行 QoS0 周期数据 */
#define AGRI_TOPIC_EVENT       AGRI_TOPIC_PREFIX "/event"       /* 上行 QoS1 报警事件 */
#define AGRI_TOPIC_CMD         AGRI_TOPIC_PREFIX "/cmd"         /* 下行 QoS1 控制指令 */
#define AGRI_TOPIC_ACK         AGRI_TOPIC_PREFIX "/ack"         /* 上行 QoS1 指令回执 */
#define AGRI_TOPIC_STATUS      AGRI_TOPIC_PREFIX "/status"      /* 保留消息 online/offline + 遗嘱 */

#endif /* AGRI_CONFIG_H */
