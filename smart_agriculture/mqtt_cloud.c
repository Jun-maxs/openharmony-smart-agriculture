/*
 * mqtt_cloud.c —— MQTT 设备上云
 *
 * 使用 Paho MQTT C 同步接口（板端为 SDK 预编译的 libmqtt.a，电脑上为 libpaho-mqtt3c，接口相同）。
 *
 * 连接参数：MQTT 3.1.1，keepAlive 60s，cleanSession=1，clientId=设备编号，
 *           遗嘱消息 status=offline（QoS1、保留），上线后立即发布 status=online（保留）。
 * 主题与 QoS：
 *   telemetry  QoS0  每 5s 一条，丢一条下一条马上补上，不值得为它重传
 *   event      QoS1  报警事件，必须送达
 *   cmd        QoS1  订阅，云端控制指令必须送达；指令里带 id，重复投递时按 id 去重
 *   ack        QoS1  执行回执
 * 心跳：库在 keepAlive 周期内没有其他报文时自动发 PINGREQ；broker 1.5 倍周期收不到报文就断开并发布遗嘱。
 * 断线重连：connectionLost 回调只置标志，主循环发现后销毁客户端，按 1s、2s、4s…32s 指数退避重连，
 *           连上后重新订阅、重新发布 online。
 * 线程模型：消息到达回调运行在库的接收线程里，只把指令拷进队列；解析、执行、回执都在本任务完成，
 *           这样业务状态只有本任务和传感器任务两处访问，由 agri_app 的互斥锁保护。
 */
#include <stdio.h>
#include <string.h>
#include "MQTTClient.h"
#include "agri_config.h"
#include "port.h"
#include "mqtt_cloud.h"

#define CMD_QUEUE_LEN      4
#define CMD_PAYLOAD_MAX    256
#define PUB_BUF_MAX        320
#define LOOP_MS            100U
#define QOS1_WAIT_MS       3000UL
#define CONNECT_TIMEOUT_S  10

typedef struct {
    char   payload[CMD_PAYLOAD_MAX];
    size_t len;
} CmdSlot;

static CmdSlot         g_cmdQueue[CMD_QUEUE_LEN];
static int             g_cmdHead = 0;
static int             g_cmdCount = 0;
static PortMutex       g_cmdLock = NULL;
static volatile int    g_connLost = 0;
static volatile int    g_online = 0;
static int             g_lastCmdId = -1;     /* QoS1 可能重复投递，按 id 去重 */

int CloudIsOnline(void)
{
    return g_online;
}

/* ---------------- 库回调（接收线程） ---------------- */
static void OnConnLost(void *context, char *cause)
{
    (void)context;
    printf("[MQTT] connection lost: %s\r\n", cause != NULL ? cause : "unknown");
    g_online = 0;
    g_connLost = 1;
}

static int OnMessage(void *context, char *topicName, int topicLen, MQTTClient_message *message)
{
    (void)context;
    (void)topicLen;
    PortMutexLock(g_cmdLock);
    if (g_cmdCount < CMD_QUEUE_LEN && message->payloadlen > 0 && message->payloadlen < CMD_PAYLOAD_MAX) {
        CmdSlot *slot = &g_cmdQueue[(g_cmdHead + g_cmdCount) % CMD_QUEUE_LEN];
        memcpy(slot->payload, message->payload, (size_t)message->payloadlen);
        slot->payload[message->payloadlen] = '\0';
        slot->len = (size_t)message->payloadlen;
        g_cmdCount++;
    } else {
        printf("[MQTT] drop message on %s (queue full or too long)\r\n", topicName);
    }
    PortMutexUnlock(g_cmdLock);
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;   /* 返回 1 表示已处理，库不再重复回调 */
}

static int PopCommand(CmdSlot *out)
{
    int ok = 0;
    PortMutexLock(g_cmdLock);
    if (g_cmdCount > 0) {
        *out = g_cmdQueue[g_cmdHead];
        g_cmdHead = (g_cmdHead + 1) % CMD_QUEUE_LEN;
        g_cmdCount--;
        ok = 1;
    }
    PortMutexUnlock(g_cmdLock);
    return ok;
}

/* ---------------- 发布 ---------------- */
static int Publish(MQTTClient client, const char *topic, const char *payload, int qos, int retained)
{
    MQTTClient_message msg = MQTTClient_message_initializer;
    MQTTClient_deliveryToken token = 0;
    int rc;

    msg.payload = (void *)payload;
    msg.payloadlen = (int)strlen(payload);
    msg.qos = qos;
    msg.retained = retained;
    rc = MQTTClient_publishMessage(client, topic, &msg, &token);
    if (rc == MQTTCLIENT_SUCCESS && qos > 0) {
        /* QoS1 等待 PUBACK，确认 broker 收到 */
        rc = MQTTClient_waitForCompletion(client, token, QOS1_WAIT_MS);
    }
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("[MQTT] publish %s failed rc=%d\r\n", topic, rc);
    }
    return rc;
}

/* 指令 id 去重：从 JSON 里粗取 "id":数字，避免为了去重再解析一遍整棵树 */
static int PeekCmdId(const char *payload)
{
    const char *p = strstr(payload, "\"id\"");
    int id = -1;
    if (p != NULL) {
        p = strchr(p, ':');
        if (p != NULL && sscanf(p + 1, "%d", &id) != 1) {
            id = -1;
        }
    }
    return id;
}

static void HandleCommands(MQTTClient client, const CloudHooks *hooks)
{
    CmdSlot slot;
    char ack[PUB_BUF_MAX];
    while (PopCommand(&slot)) {
        int id = PeekCmdId(slot.payload);
        printf("[MQTT] << %s %s\r\n", AGRI_TOPIC_CMD, slot.payload);
        if (id >= 0 && id == g_lastCmdId) {
            printf("[MQTT] duplicate cmd id=%d ignored\r\n", id);
            continue;
        }
        g_lastCmdId = id;
        ack[0] = '\0';
        hooks->onCommand(slot.payload, slot.len, ack, sizeof(ack));
        if (ack[0] != '\0' && Publish(client, AGRI_TOPIC_ACK, ack, 1, 0) == MQTTCLIENT_SUCCESS) {
            printf("[MQTT] >> %s %s\r\n", AGRI_TOPIC_ACK, ack);
        }
    }
}

/* 一次完整的会话：连接 -> 订阅 -> 循环收发，掉线或 stop 时返回；返回值表示是否曾经连上 */
static int RunSession(const CloudHooks *hooks, volatile int *stop)
{
    MQTTClient client = NULL;
    MQTTClient_connectOptions opts = MQTTClient_connectOptions_initializer;
    MQTTClient_willOptions will = MQTTClient_willOptions_initializer;
    char buf[PUB_BUF_MAX];
    uint32_t lastTelemetry = 0;
    int rc;

    rc = MQTTClient_create(&client, AGRI_MQTT_URI, AGRI_DEVICE_ID, MQTTCLIENT_PERSISTENCE_NONE, NULL);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("[MQTT] create failed rc=%d\r\n", rc);
        return 0;
    }
    (void)MQTTClient_setCallbacks(client, NULL, OnConnLost, OnMessage, NULL);

    will.topicName = AGRI_TOPIC_STATUS;
    will.message = "offline";
    will.qos = 1;
    will.retained = 1;
    opts.keepAliveInterval = AGRI_MQTT_KEEPALIVE;
    opts.cleansession = 1;
    opts.connectTimeout = CONNECT_TIMEOUT_S;
    opts.MQTTVersion = MQTTVERSION_3_1_1;
    opts.will = &will;

    printf("[MQTT] connecting %s as %s\r\n", AGRI_MQTT_URI, AGRI_DEVICE_ID);
    rc = MQTTClient_connect(client, &opts);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("[MQTT] connect failed rc=%d\r\n", rc);
        MQTTClient_destroy(&client);
        return 0;
    }
    g_connLost = 0;
    rc = MQTTClient_subscribe(client, AGRI_TOPIC_CMD, 1);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("[MQTT] subscribe failed rc=%d\r\n", rc);
        MQTTClient_disconnect(client, 1000);
        MQTTClient_destroy(&client);
        return 0;
    }
    (void)Publish(client, AGRI_TOPIC_STATUS, "online", 1, 1);
    g_online = 1;
    printf("[MQTT] connected, keepalive=%ds, subscribed %s (QoS1)\r\n", AGRI_MQTT_KEEPALIVE, AGRI_TOPIC_CMD);

    while (!*stop && !g_connLost && MQTTClient_isConnected(client)) {
        uint32_t now = PortMillis();
        int len;

        HandleCommands(client, hooks);

        len = hooks->popEvent(buf, sizeof(buf));
        if (len > 0 && Publish(client, AGRI_TOPIC_EVENT, buf, 1, 0) == MQTTCLIENT_SUCCESS) {
            printf("[MQTT] >> %s %s\r\n", AGRI_TOPIC_EVENT, buf);
        }

        if (now - lastTelemetry >= AGRI_TELEMETRY_MS) {
            lastTelemetry = now;
            len = hooks->buildTelemetry(buf, sizeof(buf));
            if (len > 0 && Publish(client, AGRI_TOPIC_TELEMETRY, buf, 0, 0) == MQTTCLIENT_SUCCESS) {
                printf("[MQTT] >> %s %s\r\n", AGRI_TOPIC_TELEMETRY, buf);
            }
        }
#ifdef AGRI_MQTT_NEED_YIELD
        MQTTClient_yield();   /* Hi3861 版 libmqtt 需要周期调用以驱动心跳 */
#endif
        PortSleepMs(LOOP_MS);
    }

    g_online = 0;
    if (MQTTClient_isConnected(client)) {
        /* 主动下线：先发 offline，再正常断开（正常断开不会触发遗嘱） */
        (void)Publish(client, AGRI_TOPIC_STATUS, "offline", 1, 1);
        MQTTClient_disconnect(client, 1000);
    }
    MQTTClient_destroy(&client);
    return 1;
}

void CloudRun(const CloudHooks *hooks, volatile int *stop)
{
    uint32_t backoff = AGRI_RECONNECT_MIN_MS;

    if (g_cmdLock == NULL) {
        g_cmdLock = PortMutexCreate();
    }
    while (!*stop) {
        if (hooks->waitNetwork != NULL && hooks->waitNetwork() != 0) {
            PortSleepMs(AGRI_RECONNECT_MIN_MS);
            continue;
        }
        if (RunSession(hooks, stop)) {
            backoff = AGRI_RECONNECT_MIN_MS;     /* 曾经连上过，退避时间复位 */
        }
        if (*stop) {
            break;
        }
        printf("[MQTT] reconnect in %lu ms\r\n", (unsigned long)backoff);
        PortSleepMs(backoff);
        backoff = backoff * 2U > AGRI_RECONNECT_MAX_MS ? AGRI_RECONNECT_MAX_MS : backoff * 2U;
    }
}
