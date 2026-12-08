# 电脑端构建：单元测试与仿真（Linux / WSL）
#   make test         编译并运行单元测试（不需要额外依赖）
#   make sim          编译仿真程序（需要 libpaho-mqtt-dev）
#   make filter-demo  输出滤波参数对比数据
# 板端代码请放进 OpenHarmony 源码树用 DevEco Device Tool 编译，见 README。

CC      ?= gcc
CFLAGS  ?= -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O2 -g
INC     := -Ismart_agriculture -Ithird_party/cJSON -Ihost
OUT     := build

PURE    := smart_agriculture/data_filter.c smart_agriculture/dht11_decode.c \
           smart_agriculture/light_convert.c smart_agriculture/agri_control.c \
           smart_agriculture/agri_cmd.c smart_agriculture/line_assembler.c \
           third_party/cJSON/cJSON.c
SIM_SRC := $(PURE) smart_agriculture/agri_app.c smart_agriculture/mqtt_cloud.c \
           host/port_posix.c host/hal_sim.c host/sim_main.c

.PHONY: all test sim filter-demo clean
all: test sim

$(OUT):
	mkdir -p $(OUT)

HDRS    := $(wildcard smart_agriculture/*.h host/*.h third_party/cJSON/*.h)

$(OUT)/unit_tests: $(PURE) tests/test_main.c $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) $(filter %.c,$^) -lm -o $@

test: $(OUT)/unit_tests
	./$(OUT)/unit_tests

$(OUT)/agri_sim: $(SIM_SRC) $(HDRS) | $(OUT)
	$(CC) $(CFLAGS) $(INC) $(SIM_DEFS) $(filter %.c,$^) -lpaho-mqtt3c -lpthread -lm -o $@

sim: $(OUT)/agri_sim

filter-demo: | $(OUT)
	$(CC) $(CFLAGS) $(INC) smart_agriculture/data_filter.c tests/filter_demo.c -lm -o $(OUT)/filter_demo
	./$(OUT)/filter_demo > $(OUT)/filter_demo.csv

clean:
	rm -rf $(OUT)
