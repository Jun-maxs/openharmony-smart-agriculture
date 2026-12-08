#!/usr/bin/env bash
# cloud_console.sh —— 云端控制台：订阅设备全部主题，并在约定时间点下发控制指令
# 用法：host/cloud_console.sh [broker] [device]   与仿真程序同时启动
# 每条指令按“启动后第 N 秒”发送，后台发出，网络慢时不会让后面的指令顺延。
set -u
BROKER=${1:-broker.hivemq.com}
DEV=${2:-agri-6960}
BASE="agri/$DEV"
LOG=${CLOUD_LOG:-build/cloud.log}
T0=$(date +%s)

# 订阅：-v 打印主题，-q 1 订阅 QoS1；时间戳便于和串口日志对照
mosquitto_sub -h "$BROKER" -t "$BASE/#" -q 1 -v -F '%I %t %p' > "$LOG" &
SUB=$!

at() {   # at <启动后秒数> <json>
    local wait=$(( $1 - ($(date +%s) - T0) ))
    [ "$wait" -gt 0 ] && sleep "$wait"
    mosquitto_pub -h "$BROKER" -t "$BASE/cmd" -q 1 -m "$2" &
}

at 24 '{"id":101,"get":true}'
at 41 '{"id":102,"mode":"manual","fan":100,"fill":60}'
at 45 '{"id":102,"mode":"manual","fan":100,"fill":60}'
at 49 '{"id":103,"mode":"auto"}'
at 54 '{"id":104,"fan":150}'
at 71 '{"id":105,"mute":true}'
sleep 16
kill $SUB
