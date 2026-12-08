/*
 * data_filter.h —— 带异常值剔除的滑动平均滤波器
 */
#ifndef DATA_FILTER_H
#define DATA_FILTER_H

#include <stdint.h>

#define FILTER_WINDOW_MAX   16
#define FILTER_REJECT_LIMIT 3   /* 连续剔除 3 次，认定是真实的阶跃变化 */

typedef struct {
    float   buf[FILTER_WINDOW_MAX];  /* 环形缓冲区 */
    float   sum;                     /* 窗口内样本之和，避免每次重新累加 */
    float   maxStep;                 /* 新样本偏离均值超过它即视为异常 */
    uint8_t size;                    /* 窗口长度 N */
    uint8_t count;                   /* 已有样本数（未满窗时 < N） */
    uint8_t head;                    /* 下一个写入位置 */
    uint8_t rejectRun;               /* 连续被剔除的次数 */
} MovingAvgFilter;

/* window 取 1~FILTER_WINDOW_MAX；maxStep <= 0 表示不剔除异常值 */
void  FilterInit(MovingAvgFilter *f, uint8_t window, float maxStep);

/* 送入一个原始样本，返回滤波后的值；rejected 非空时回填本样本是否被剔除 */
float FilterPush(MovingAvgFilter *f, float sample, int *rejected);

/* 当前滤波输出（窗口均值），没有样本时返回 0 */
float FilterValue(const MovingAvgFilter *f);

#endif /* DATA_FILTER_H */
