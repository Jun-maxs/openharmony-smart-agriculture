/*
 * wifi_sta.h —— Wi-Fi STA 模式联网
 */
#ifndef WIFI_STA_H
#define WIFI_STA_H

/* 阻塞直到连上热点并通过 DHCP 拿到 IP；成功返回 0 */
int WifiStaConnect(const char *ssid, const char *pwd);
/* 当前是否处于已连接且有 IP 的状态 */
int WifiStaIsConnected(void);

#endif /* WIFI_STA_H */
