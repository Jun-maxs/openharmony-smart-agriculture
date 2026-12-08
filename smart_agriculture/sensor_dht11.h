/*
 * sensor_dht11.h —— DHT11 温湿度传感器（单总线）
 */
#ifndef SENSOR_DHT11_H
#define SENSOR_DHT11_H

#include <stdint.h>

typedef struct {
    float temperature;   /* 摄氏度 */
    float humidity;      /* 相对湿度 %RH */
} Dht11Data;

typedef enum {
    DHT11_OK = 0,
    DHT11_ERR_NO_RESPONSE = -1,   /* 主机拉低后传感器没有回应 80us 低电平 */
    DHT11_ERR_TIMEOUT = -2,       /* 数据位电平保持超时，通常是线路干扰或接触不良 */
    DHT11_ERR_CHECKSUM = -3,      /* 校验和不符 */
    DHT11_ERR_RANGE = -4          /* 数值超出器件量程 */
} Dht11Status;

/* 数据位判定阈值：'0' 的高电平约 26~28us，'1' 约 70us，取中间 40us */
#define DHT11_BIT_THRESHOLD_US 40U

/* ---- 与硬件无关的纯逻辑，可在电脑上单元测试 ---- */
uint8_t     Dht11BitFromHighUs(uint32_t highUs);
Dht11Status Dht11Decode(const uint8_t raw[5], Dht11Data *out);
const char *Dht11StatusName(Dht11Status st);

/* ---- 硬件读取（板端实现在 sensor_dht11.c，电脑仿真实现在 host/hal_sim.c） ---- */
void        Dht11Init(void);
Dht11Status Dht11Read(Dht11Data *out);

#endif /* SENSOR_DHT11_H */
