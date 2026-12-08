#!/usr/bin/env bash
# cloud_console.sh —— 云端控制台：订阅设备全部主题，并按时间点下发控制指令
# 用法：host/cloud_console.sh [broker] [device]   与仿真程序同时启动
set -u
BROKER=${1:-broker.emqx.io}
DEV=${2:-agri-6960}
BASE="agri/$DEV"
LOG=${CLOUD_LOG:-build/cloud.log}

# 订阅：-v 打印主题，-q 1 订阅 QoS1；时间戳便于和串口日志对照
mosquitto_sub -h "$BROKER" -t "$BASE/#" -q 1 -v -F '%I %t %p' > "$LOG" &
SUB=$!
sleep 1

send() {   # send <延时秒> <json>
    sleep "$1"
    echo "$(date '+%Y-%m-%dT%H:%M:%S') [console] publish $BASE/cmd $2" >> "$LOG"
    mosquitto_pub -h "$BROKER" -t "$BASE/cmd" -q 1 -m "$2"
}

send 23 '{"id":101,"get":true}'
send 17 '{"id":102,"mode":"manual","fan":100,"fill":60}'
send 4  '{"id":102,"mode":"manual","fan":100,"fill":60}'
send 4  '{"id":103,"mode":"auto"}'
send 4  '{"id":104,"fan":150}'
send 17 '{"id":105,"mute":true}'
sleep 16
kill $SUB
