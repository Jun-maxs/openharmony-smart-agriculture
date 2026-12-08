#!/usr/bin/env bash
# reconnect_test.sh —— 断线重连与遗嘱验证（本机 mosquitto）
#   1) 运行中停掉 broker 10 秒，观察 connectionLost 与 1s/2s/4s/8s 指数退避重连
#   2) 最后 kill -9 仿真进程（相当于设备突然断电），观察 broker 代发遗嘱 offline
set -u
OUT=build
gcc -std=c99 -D_DEFAULT_SOURCE -O2 -Ismart_agriculture -Ithird_party/cJSON -Ihost \
    -DAGRI_MQTT_URI='"tcp://127.0.0.1:1883"' \
    smart_agriculture/data_filter.c smart_agriculture/dht11_decode.c smart_agriculture/light_convert.c \
    smart_agriculture/agri_control.c smart_agriculture/agri_cmd.c smart_agriculture/line_assembler.c \
    third_party/cJSON/cJSON.c smart_agriculture/agri_app.c smart_agriculture/mqtt_cloud.c \
    host/port_posix.c host/hal_sim.c host/sim_main.c -lpaho-mqtt3c -lpthread -lm -o $OUT/agri_sim_local
printf '60 END\n' > $OUT/reconnect_script.txt
mosquitto -p 1883 >/dev/null 2>&1 & BROKER=$!
sleep 1
mosquitto_sub -h 127.0.0.1 -t 'agri/agri-6960/status' -v -F '%I %t %p' > $OUT/reconnect_status.log & SUB=$!
./$OUT/agri_sim_local $OUT/reconnect_script.txt > $OUT/reconnect.log 2>&1 & SIM=$!
sleep 8;  echo "$(date '+%H:%M:%S') [test] stop broker" >> $OUT/reconnect.log; kill $BROKER; wait $BROKER 2>/dev/null
sleep 10; echo "$(date '+%H:%M:%S') [test] start broker" >> $OUT/reconnect.log
mosquitto -p 1883 >/dev/null 2>&1 & BROKER=$!
sleep 1
mosquitto_sub -h 127.0.0.1 -t 'agri/agri-6960/status' -v -F '%I %t %p' >> $OUT/reconnect_status.log & SUB2=$!
sleep 20; echo "$(date '+%H:%M:%S') [test] kill -9 device" >> $OUT/reconnect.log; kill -9 $SIM
sleep 3
kill $SUB $SUB2 $BROKER 2>/dev/null
