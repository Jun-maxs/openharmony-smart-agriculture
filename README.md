# 基于 OpenHarmony 的智慧农业环境监测与设备控制系统

讯方鸿蒙实验箱 HI_MODULE（Hi3861V100，OpenHarmony LiteOS-M）上的智能农业综合项目：采集温湿度与光照，经滑动平均滤波后按阈值自动控制通风电机与补光灯，超限时声光报警；通过 UART 与上位机交互，通过 Wi-Fi + MQTT 上云，支持云端远程控制。

《鸿蒙嵌入式设备开发》期末大作业 · 《鸿蒙IoT设备综合项目实训》任务 A（智能农业业务模块）

## 功能

| 子系统 | 实现 |
| --- | --- |
| 环境感知 | DHT11 单总线温湿度（GPIO7）、光敏电阻光照 ADC（GPIO5 / ADC2） |
| 数据处理 | 滑动平均滤波（温湿度窗口 5、光照窗口 8）+ 异常值剔除 + 阶跃识别 |
| 设备控制 | 通风电机 PWM1（GPIO8，10kHz 调速）、补光灯 PWM0（GPIO9，5kHz 调光）、报警灯 GPIO2、蜂鸣器 GPIO12、模式键 GPIO11（下降沿中断） |
| 人机交互 | 0.96 寸 OLED（I2C0）四行显示；UART1（GPIO0/1，115200 8N1）文本指令 |
| 网络上云 | Wi-Fi STA + DHCP；MQTT 3.1.1，keepAlive 60s，遗嘱 offline，指数退避重连 |

## 目录

```
smart_agriculture/     板端工程，整个目录复制到 src/applications/sample/wifi-iot/app/
  agri_main.c          入口：创建 SensorTask / UartTask / CloudTask
  agri_app.c           应用层：采集 -> 滤波 -> 决策 -> 执行 -> 显示 -> 上报
  agri_control.c       阈值、回差、自动/手动模式、报警（纯逻辑）
  agri_cmd.c           串口文本指令、云端 JSON 指令、JSON 封装（纯逻辑）
  data_filter.c        滑动平均滤波（纯逻辑）
  dht11_decode.c       DHT11 帧解析与校验（纯逻辑）
  sensor_dht11.c       DHT11 单总线时序驱动
  light_convert.c      ADC -> 电压 -> 光照% -> lux（纯逻辑）
  sensor_light.c       ADC 采集
  actuator.c           PWM、GPIO、按键中断、OLED 页面
  uart_link.c          UART1 收发；line_assembler.c 按行切分（纯逻辑）
  wifi_sta.c           Wi-Fi STA 联网
  mqtt_cloud.c         MQTT 上云（板端 libmqtt.a / 电脑 libpaho-mqtt3c 共用）
  port_ohos.c          CMSIS-RTOS2 适配
  agri_config.h        引脚、阈值、周期、网络参数
  BUILD.gn             编译配置
host/                  电脑仿真：同一份业务代码 + 仿真硬件层，连真实 MQTT broker
tests/                 单元测试（182 项）与滤波参数对比
third_party/cJSON      与 OpenHarmony 源码树相同版本的 cJSON（MIT），供电脑端编译
```

## 板端编译与烧录

1. 获取 SDK：`git clone https://gitee.com/perrygitee/hi3861-open-harmony.git`（放在磁盘根目录，路径不超过 260 字符）。
2. 把 `smart_agriculture/` 复制到 `src/applications/sample/wifi-iot/app/`。
3. 修改 `src/applications/sample/wifi-iot/app/BUILD.gn`：

```gn
lite_component("app") {
    features = [
        "smart_agriculture:smart_agriculture",
    ]
}
```

4. 确认 `device/hisilicon/hispark_pegasus/sdk_liteos/build/config/usr_config.mk` 中 `CONFIG_I2C_SUPPORT=y`、`CONFIG_PWM_SUPPORT=y`、`CONFIG_UART1_SUPPORT=y`。
5. 在 `agri_config.h` 填写 2.4GHz 热点的 `AGRI_WIFI_SSID`、`AGRI_WIFI_PWD`。
6. DevEco Device Tool 点击 Build，生成 `out/hispark_pegasus/wifiiot_hispark_pegasus/Hi3861_wifiiot_app_allinone.bin`；Upload 或 HiBurn（921600bps）烧录，复位运行。
7. MobaXterm 打开 UART0（115200）看日志，打开 UART1 发送指令。

## 电脑端验证（Linux / WSL）

```bash
sudo apt install build-essential libpaho-mqtt-dev mosquitto mosquitto-clients
make test                                   # 182 项单元测试
make sim                                    # 编译仿真程序
host/cloud_console.sh & ./build/agri_sim host/scenario.txt build/trace.csv   # 80 秒联网仿真
host/reconnect_test.sh                      # 断线重连与遗嘱验证
host/board_check.sh <hi3861-open-harmony/src>   # 用 SDK 头文件检查板端代码
```

## 串口指令（UART1，一行一条）

| 指令 | 作用 |
| --- | --- |
| `GET` | 返回当前温湿度、光照、执行器、模式、报警 |
| `MODE AUTO` / `MODE MANUAL` | 切换模式 |
| `FAN 0-100` / `LIGHT 0-100` | 指定风扇 / 补光占空比（自动进入手动模式） |
| `TH <名称> <值>` | 修改阈值：temp_high、temp_alarm、temp_low、hum_high、hum_low、light_low、light_alarm |
| `MUTE` | 蜂鸣器静音（报警灯仍闪烁） |
| `HELP` | 列出指令 |

## MQTT 主题

| 主题 | 方向 | QoS | 内容 |
| --- | --- | --- | --- |
| `agri/agri-6960/telemetry` | 上行 | 0 | 每 5s：`{"dev","seq","temp","hum","light","lux","fan","fill","mode","alarm"}` |
| `agri/agri-6960/event` | 上行 | 1 | 新出现的报警 |
| `agri/agri-6960/cmd` | 下行 | 1 | `{"id":1,"mode":"manual","fan":60,"fill":40,"th":{"name":"temp_high","value":28},"mute":true,"get":true}` |
| `agri/agri-6960/ack` | 上行 | 1 | `{"id":1,"result":"ok","msg":"..."}` |
| `agri/agri-6960/status` | 上行 | 1 保留 | `online`；遗嘱 `offline` |

## 许可

本项目代码 Apache-2.0；`oled_ssd1306.*`、`oled_fonts.h` 来自 HiHope（Apache-2.0）；cJSON 为 MIT。
