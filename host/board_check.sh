#!/usr/bin/env bash
# board_check.sh —— 用 OpenHarmony 源码树的头文件对板端代码做语法与类型检查（不链接）
# 用法：host/board_check.sh <OpenHarmony 源码根目录 src>
set -u
S=${1:?usage: board_check.sh <hi3861-open-harmony/src>}
cd "$(dirname "$0")/../smart_agriculture"
INC="-I. -I$S/utils/native/lite/include -I$S/device/hisilicon/hispark_pegasus/hi3861_adapter/kal/cmsis
 -I$S/base/iot_hardware/peripheral/interfaces/kits -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/third_party/lwip_sack/include
 -I$S/foundation/communication/wifi_lite/interfaces/wifiservice
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/third_party/paho.mqtt.c/include/mqtt -I$S/third_party/cJSON
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/kernel/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/kernel/base/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/targets/hi3861v100/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/arch/risc-v/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/arch
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/platform/os/Huawei_LiteOS/components/lib/libsec/include
 -I$S/device/hisilicon/hispark_pegasus/sdk_liteos/config"
rc=0
# wifi_sta.c 依赖 lwIP 内部头文件（sys_sem 等由 RISC-V 交叉编译配置决定），只能用板端工具链编译，
# 它与老师仓库 smart_industry/smart_http.c 使用同一组 Wi-Fi/lwIP 接口与头文件。
for f in agri_main.c agri_app.c actuator.c sensor_dht11.c sensor_light.c uart_link.c port_ohos.c mqtt_cloud.c; do
    out=$(gcc -fsyntax-only -std=gnu99 -m32 -Wall -Wextra -DWITH_LWIP -DAGRI_MQTT_NEED_YIELD $INC "$f" 2>&1)
    if [ -n "$out" ]; then echo "== $f"; echo "$out" | grep -E 'error|warning' | head -8; rc=1; else echo "ok  $f"; fi
done
exit $rc
