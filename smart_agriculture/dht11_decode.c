/*
 * dht11_decode.c —— DHT11 数据帧解析（与硬件无关）
 *
 * 一帧 40bit = 5 字节，高位先出：
 *   byte0 湿度整数  byte1 湿度小数  byte2 温度整数  byte3 温度小数(bit7 为负号)  byte4 校验和
 * 校验和 = (byte0 + byte1 + byte2 + byte3) 的低 8 位。
 */
#include "sensor_dht11.h"

uint8_t Dht11BitFromHighUs(uint32_t highUs)
{
    /* 每个数据位都以 50us 低电平开始，随后高电平的长短决定是 0 还是 1 */
    return (uint8_t)(highUs > DHT11_BIT_THRESHOLD_US ? 1U : 0U);
}

Dht11Status Dht11Decode(const uint8_t raw[5], Dht11Data *out)
{
    uint8_t sum = (uint8_t)(raw[0] + raw[1] + raw[2] + raw[3]);
    float temp;
    float hum;

    if (sum != raw[4]) {
        return DHT11_ERR_CHECKSUM;
    }

    hum = (float)raw[0] + (float)raw[1] * 0.1f;
    temp = (float)raw[2] + (float)(raw[3] & 0x7FU) * 0.1f;
    if ((raw[3] & 0x80U) != 0U) {
        temp = -temp;
    }

    /* DHT11 量程 0~50°C、20~90%RH，留余量后仍越界说明是错帧 */
    if (hum > 100.0f || temp < -20.0f || temp > 60.0f) {
        return DHT11_ERR_RANGE;
    }

    out->temperature = temp;
    out->humidity = hum;
    return DHT11_OK;
}

const char *Dht11StatusName(Dht11Status st)
{
    switch (st) {
        case DHT11_OK:              return "OK";
        case DHT11_ERR_NO_RESPONSE: return "NO_RESPONSE";
        case DHT11_ERR_TIMEOUT:     return "TIMEOUT";
        case DHT11_ERR_CHECKSUM:    return "CHECKSUM";
        case DHT11_ERR_RANGE:       return "RANGE";
        default:                    return "UNKNOWN";
    }
}
