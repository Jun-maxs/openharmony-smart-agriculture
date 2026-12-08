/*
 * test_main.c —— 与硬件无关模块的单元测试（电脑上运行：make test）
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "agri_cmd.h"
#include "agri_control.h"
#include "data_filter.h"
#include "sensor_dht11.h"
#include "sensor_light.h"
#include "uart_link.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) {                                                              \
            g_pass++;                                                            \
        } else {                                                                 \
            g_fail++;                                                            \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                        \
    } while (0)
#define NEAR(a, b, eps) (fabs((double)(a) - (double)(b)) <= (eps))

static void TestFilter(void)
{
    MovingAvgFilter f;
    int rej = 0;
    int i;
    float v = 0.0f;

    printf("[filter]\n");
    FilterInit(&f, 4, 5.0f);
    CHECK(NEAR(FilterPush(&f, 20.0f, &rej), 20.0, 1e-4) && !rej);
    CHECK(NEAR(FilterPush(&f, 22.0f, &rej), 21.0, 1e-4));
    (void)FilterPush(&f, 24.0f, NULL);
    CHECK(NEAR(FilterPush(&f, 26.0f, NULL), 23.0, 1e-4));       /* 满窗 (20+22+24+26)/4 */
    CHECK(NEAR(FilterPush(&f, 28.0f, NULL), 25.0, 1e-4));       /* 滑出 20 */
    /* 单点尖峰被剔除，输出不变 */
    CHECK(NEAR(FilterPush(&f, 60.0f, &rej), 25.0, 1e-4) && rej);
    (void)FilterPush(&f, 25.0f, &rej);          /* 正常样本清零连续剔除计数 */
    CHECK(!rej && f.rejectRun == 0);
    /* 连续 3 次偏离判定为真实阶跃，重新起算 */
    (void)FilterPush(&f, 40.0f, &rej);
    CHECK(rej);
    (void)FilterPush(&f, 40.0f, &rej);
    CHECK(rej);
    v = FilterPush(&f, 40.0f, &rej);
    CHECK(!rej && NEAR(v, 40.0, 1e-4));
    /* 不剔除模式 */
    FilterInit(&f, 3, 0.0f);
    for (i = 0; i < 3; i++) {
        v = FilterPush(&f, (float)(i * 30), NULL);
    }
    CHECK(NEAR(v, 30.0, 1e-4));
    /* 窗口上限保护 */
    FilterInit(&f, 99, 0.0f);
    CHECK(f.size == FILTER_WINDOW_MAX);
}

static void TestDht11(void)
{
    uint8_t ok[5] = {61, 0, 26, 5, 92};          /* 61.0%RH 26.5°C，校验 61+0+26+5=92 */
    uint8_t neg[5] = {40, 0, 5, 0x83, 0};
    uint8_t bad[5] = {61, 0, 26, 5, 93};
    uint8_t range[5] = {200, 0, 26, 0, 226};
    Dht11Data d;

    printf("[dht11]\n");
    CHECK(Dht11BitFromHighUs(27) == 0);
    CHECK(Dht11BitFromHighUs(70) == 1);
    CHECK(Dht11BitFromHighUs(40) == 0);           /* 阈值上取 0 */
    CHECK(Dht11Decode(ok, &d) == DHT11_OK);
    CHECK(NEAR(d.humidity, 61.0, 1e-4) && NEAR(d.temperature, 26.5, 1e-4));
    neg[4] = (uint8_t)(neg[0] + neg[1] + neg[2] + neg[3]);
    CHECK(Dht11Decode(neg, &d) == DHT11_OK && NEAR(d.temperature, -5.3, 1e-4));
    CHECK(Dht11Decode(bad, &d) == DHT11_ERR_CHECKSUM);
    CHECK(Dht11Decode(range, &d) == DHT11_ERR_RANGE);
    CHECK(strcmp(Dht11StatusName(DHT11_ERR_TIMEOUT), "TIMEOUT") == 0);
}

static void TestLight(void)
{
    LightData l;
    printf("[light]\n");
    CHECK(LightRawToMv(0) == 0);
    CHECK(LightRawToMv(4095) == 7198);           /* 4095*7200/4096 */
    CHECK(LightRawToMv(1877) == 3299);
    CHECK(LightMvToPercent(0) == 100);
    CHECK(LightMvToPercent(3300) == 0);
    CHECK(LightMvToPercent(1650) == 50);
    CHECK(LightMvToLux(3300) == 0);
    /* V=1650mV 时 R=10k，lux=10*(15k/10k)^(1/0.7)≈17.8 */
    CHECK(LightMvToLux(1650) == 18);
    CHECK(LightMvToLux(400) > LightMvToLux(1650));   /* 越亮电压越低、照度越高 */
    LightConvert(512, &l);
    CHECK(l.mv == 900 && l.percent == 73);
}

static AgriSample Sample(float t, float h, uint8_t light)
{
    AgriSample s;
    memset(&s, 0, sizeof(s));
    s.temp = t;
    s.hum = h;
    s.light = light;
    s.dhtOk = 1;
    return s;
}

static void TestControl(void)
{
    AgriState s;
    AgriSample in;
    uint16_t na;
    char buf[64];

    printf("[control]\n");
    AgriInit(&s);
    in = Sample(26.0f, 60.0f, 70);
    CHECK(AgriUpdate(&s, &in) == 0 && s.fanDuty == 0 && s.fillDuty == 0 && s.alarm == 0);

    /* 温度达到 30°C 开风扇，占空比 40% 起步，32°C 时 64% */
    in = Sample(30.0f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 40);
    in = Sample(32.0f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 64);
    /* 回差：29.5°C 仍开（60%），29°C 关 */
    in = Sample(29.5f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 60);
    in = Sample(29.0f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 0);
    /* 只因湿度开风扇 */
    in = Sample(25.0f, 82.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 60);
    in = Sample(25.0f, 76.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 60);                       /* 76 > 75 仍在回差内 */
    in = Sample(25.0f, 74.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 0);

    /* 补光：<30% 开，>=40% 关；20% 光照时占空比 20+(40-20)*3=80 */
    in = Sample(25.0f, 60.0f, 20);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fillDuty == 80);
    in = Sample(25.0f, 60.0f, 35);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fillDuty == 35);
    in = Sample(25.0f, 60.0f, 40);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fillDuty == 0);

    /* 报警：只在新出现时返回 */
    in = Sample(36.0f, 60.0f, 70);
    na = AgriUpdate(&s, &in);
    CHECK(na == ALM_TEMP_HIGH && s.fanDuty == 100);
    na = AgriUpdate(&s, &in);
    CHECK(na == 0 && s.alarm == ALM_TEMP_HIGH);
    in = Sample(36.0f, 25.0f, 10);
    na = AgriUpdate(&s, &in);
    CHECK(na == (ALM_HUM_LOW | ALM_LIGHT_LOW));
    AgriAlarmText(s.alarm, buf, sizeof(buf));
    CHECK(strcmp(buf, "TEMP_HIGH|HUM_LOW|LIGHT_LOW") == 0);
    in.dhtOk = 0;
    (void)AgriUpdate(&s, &in);
    CHECK((s.alarm & ALM_DHT_FAIL) != 0 && (s.alarm & ALM_TEMP_HIGH) == 0);
    in = Sample(25.0f, 60.0f, 70);
    s.muted = 1;
    (void)AgriUpdate(&s, &in);
    CHECK(s.alarm == 0 && s.muted == 0);
    AgriAlarmText(0, buf, sizeof(buf));
    CHECK(strcmp(buf, "NONE") == 0);

    /* 手动模式：沿用当前输出，之后按指定值输出，报警仍生效 */
    in = Sample(31.0f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    AgriSetMode(&s, AGRI_MODE_MANUAL);
    CHECK(s.manualFan == 52);
    AgriSetManual(&s, 0, 50);
    in = Sample(36.0f, 60.0f, 70);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 0 && s.fillDuty == 50 && (s.alarm & ALM_TEMP_HIGH));
    AgriSetMode(&s, AGRI_MODE_AUTO);
    (void)AgriUpdate(&s, &in);
    CHECK(s.fanDuty == 100);

    /* 阈值设置与越界保护 */
    CHECK(AgriSetThreshold(&s, "temp_high", 28.0f) == 0 && NEAR(s.th.tempHigh, 28.0, 1e-4));
    CHECK(AgriSetThreshold(&s, "temp_high", 80.0f) != 0);
    CHECK(AgriSetThreshold(&s, "light_low", 45.0f) == 0 && s.th.lightLow == 45);
    CHECK(AgriSetThreshold(&s, "nope", 1.0f) != 0);
}

static void TestCommands(void)
{
    AgriCommand c;
    AgriState s;
    char err[64];
    char msg[128];
    char buf[320];
    const char *j1 = "{\"id\":7,\"mode\":\"manual\",\"fan\":60,\"fill\":40}";
    const char *j2 = "{\"id\":8,\"th\":{\"name\":\"hum_high\",\"value\":75}}";

    printf("[commands]\n");
    CHECK(AgriCmdFromLine("GET", &c, err, sizeof(err)) == 0 && c.flags == CMD_QUERY);
    CHECK(AgriCmdFromLine("  mode   Manual ", &c, err, sizeof(err)) == 0 && c.mode == AGRI_MODE_MANUAL);
    CHECK(AgriCmdFromLine("FAN 75", &c, err, sizeof(err)) == 0 && c.fan == 75 && c.flags == CMD_HAS_FAN);
    CHECK(AgriCmdFromLine("LIGHT 101", &c, err, sizeof(err)) != 0);
    CHECK(AgriCmdFromLine("FAN 5x", &c, err, sizeof(err)) != 0);
    CHECK(AgriCmdFromLine("TH temp_high 28.5", &c, err, sizeof(err)) == 0 && NEAR(c.thValue, 28.5, 1e-4));
    CHECK(AgriCmdFromLine("TH temp_high", &c, err, sizeof(err)) != 0);
    CHECK(AgriCmdFromLine("REBOOT", &c, err, sizeof(err)) != 0 && strstr(err, "unknown") != NULL);
    CHECK(AgriCmdFromLine("", &c, err, sizeof(err)) != 0);

    CHECK(AgriCmdFromJson(j1, strlen(j1), &c, err, sizeof(err)) == 0);
    CHECK(c.id == 7 && c.fan == 60 && c.fill == 40 && c.mode == AGRI_MODE_MANUAL);
    CHECK(AgriCmdFromJson(j2, strlen(j2), &c, err, sizeof(err)) == 0 && strcmp(c.thName, "hum_high") == 0);
    CHECK(AgriCmdFromJson("{\"fan\":150}", 11, &c, err, sizeof(err)) != 0);
    CHECK(AgriCmdFromJson("not json", 8, &c, err, sizeof(err)) != 0);
    CHECK(AgriCmdFromJson("{\"x\":1}", 7, &c, err, sizeof(err)) != 0);

    /* 执行：设置风扇会自动进入手动模式 */
    AgriInit(&s);
    (void)AgriCmdFromLine("FAN 75", &c, err, sizeof(err));
    CHECK(AgriCmdApply(&s, &c, msg, sizeof(msg)) == 0 && s.mode == AGRI_MODE_MANUAL && s.fanDuty == 75);
    (void)AgriCmdFromJson(j2, strlen(j2), &c, err, sizeof(err));
    CHECK(AgriCmdApply(&s, &c, msg, sizeof(msg)) == 0 && NEAR(s.th.humHigh, 75.0, 1e-4));
    (void)AgriCmdFromLine("TH hum_high 300", &c, err, sizeof(err));
    CHECK(AgriCmdApply(&s, &c, msg, sizeof(msg)) != 0);

    /* JSON 输出可被 cJSON 再解析 */
    s.last = Sample(26.4f, 61.0f, 72);
    CHECK(AgriJsonTelemetry(&s, 3, buf, sizeof(buf)) > 0);
    CHECK(strstr(buf, "\"temp\":26.4") != NULL && strstr(buf, "\"mode\":\"manual\"") != NULL);
    CHECK(AgriJsonAck(7, 1, "done", buf, sizeof(buf)) > 0 && strcmp(buf, "{\"id\":7,\"result\":\"ok\",\"msg\":\"done\"}") == 0);
    CHECK(AgriJsonTelemetry(&s, 3, buf, 16) < 0);       /* 缓冲区太小要报错，不能截断成坏 JSON */
}

static void TestLineAssembler(void)
{
    LineAssembler la;
    char out[UART_LINE_MAX];
    const char *stream = "GET\r\n\r\nFAN 50\n";
    int lines = 0;
    size_t i;

    printf("[uart]\n");
    LineAssemblerReset(&la);
    for (i = 0; i < strlen(stream); i++) {
        if (LineAssemblerFeed(&la, stream[i], out, sizeof(out))) {
            lines++;
            CHECK((lines == 1 && strcmp(out, "GET") == 0) || (lines == 2 && strcmp(out, "FAN 50") == 0));
        }
    }
    CHECK(lines == 2);
    /* 超长行整行丢弃，下一行正常 */
    for (i = 0; i < 100; i++) {
        CHECK(LineAssemblerFeed(&la, 'A', out, sizeof(out)) == 0);
    }
    CHECK(LineAssemblerFeed(&la, '\n', out, sizeof(out)) == 0);
    (void)LineAssemblerFeed(&la, 'O', out, sizeof(out));
    (void)LineAssemblerFeed(&la, 'K', out, sizeof(out));
    CHECK(LineAssemblerFeed(&la, '\r', out, sizeof(out)) == 1 && strcmp(out, "OK") == 0);
}

int main(void)
{
    TestFilter();
    TestDht11();
    TestLight();
    TestControl();
    TestCommands();
    TestLineAssembler();
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
