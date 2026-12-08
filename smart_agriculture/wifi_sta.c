/*
 * wifi_sta.c —— Wi-Fi STA 模式联网（Hi3861 板端，wifi_lite 接口）
 *
 * 流程：EnableWifi -> AddDeviceConfig -> ConnectTo -> 轮询 GetLinkedInfo 等到 WIFI_CONNECTED
 *       -> netifapi_dhcp_start 启动 DHCP -> 轮询网卡地址直到非 0.0.0.0
 * 任何一步失败都整体重试，间隔 3s，直到成功。
 */
#include <stdio.h>
#include <string.h>
#include "cmsis_os2.h"
#include "wifi_device.h"
#include "lwip/netifapi.h"
#include "lwip/ip4_addr.h"
#include "port.h"
#include "wifi_sta.h"

#define WIFI_LINK_WAIT_MS   10000U
#define WIFI_DHCP_WAIT_MS   15000U
#define WIFI_POLL_MS        500U
#define WIFI_RETRY_MS       3000U

static int g_netId = -1;

static int WaitLinked(void)
{
    WifiLinkedInfo info;
    uint32_t waited = 0;
    while (waited < WIFI_LINK_WAIT_MS) {
        memset(&info, 0, sizeof(info));
        if (GetLinkedInfo(&info) == WIFI_SUCCESS && info.connState == WIFI_CONNECTED) {
            printf("[WIFI] linked to %s, rssi=%d\r\n", info.ssid, info.rssi);
            return 0;
        }
        PortSleepMs(WIFI_POLL_MS);
        waited += WIFI_POLL_MS;
    }
    return -1;
}

static int WaitDhcp(void)
{
    struct netif *iface = netifapi_netif_find("wlan0");
    ip4_addr_t ip;
    ip4_addr_t mask;
    ip4_addr_t gw;
    uint32_t waited = 0;

    if (iface == NULL) {
        printf("[WIFI] wlan0 not found\r\n");
        return -1;
    }
    (void)netifapi_dhcp_start(iface);
    while (waited < WIFI_DHCP_WAIT_MS) {
        (void)netifapi_netif_get_addr(iface, &ip, &mask, &gw);
        if (ip.addr != 0U) {
            printf("[WIFI] DHCP ok, ip=%s", ip4addr_ntoa(&ip));
            printf(" gw=%s\r\n", ip4addr_ntoa(&gw));   /* ip4addr_ntoa 用静态缓冲区，分两次打印 */
            return 0;
        }
        PortSleepMs(WIFI_POLL_MS);
        waited += WIFI_POLL_MS;
    }
    printf("[WIFI] DHCP timeout\r\n");
    return -1;
}

int WifiStaConnect(const char *ssid, const char *pwd)
{
    WifiDeviceConfig config;

    if (IsWifiActive() != WIFI_STA_ACTIVE) {
        (void)EnableWifi();
    }
    memset(&config, 0, sizeof(config));
    (void)strncpy(config.ssid, ssid, sizeof(config.ssid) - 1);
    (void)strncpy(config.preSharedKey, pwd, sizeof(config.preSharedKey) - 1);
    config.securityType = WIFI_SEC_TYPE_PSK;     /* WPA/WPA2-PSK */

    for (;;) {
        printf("[WIFI] connecting to %s ...\r\n", ssid);
        if (g_netId < 0 && AddDeviceConfig(&config, &g_netId) != WIFI_SUCCESS) {
            printf("[WIFI] AddDeviceConfig failed\r\n");
        } else if (ConnectTo(g_netId) != WIFI_SUCCESS) {
            printf("[WIFI] ConnectTo failed\r\n");
        } else if (WaitLinked() != 0) {
            printf("[WIFI] link timeout, is the AP 2.4GHz?\r\n");
        } else if (WaitDhcp() == 0) {
            return 0;
        }
        PortSleepMs(WIFI_RETRY_MS);
    }
}

int WifiStaIsConnected(void)
{
    WifiLinkedInfo info;
    memset(&info, 0, sizeof(info));
    return GetLinkedInfo(&info) == WIFI_SUCCESS && info.connState == WIFI_CONNECTED;
}
