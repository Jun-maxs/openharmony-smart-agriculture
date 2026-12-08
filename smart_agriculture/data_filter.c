/*
 * data_filter.c —— 带异常值剔除的滑动平均滤波器
 *
 * 1. 滑动平均：y = (x[n] + x[n-1] + ... + x[n-N+1]) / N，用环形缓冲区 + 累加和实现，
 *    每次只做一次加法、一次减法，O(1) 复杂度，适合 MCU。
 * 2. 异常值剔除：新样本与当前均值之差超过 maxStep 时丢弃（DHT11 偶发的
 *    错位帧、ADC 受电机干扰产生的尖峰都属于这一类）。
 * 3. 阶跃识别：连续 FILTER_REJECT_LIMIT 次被剔除，说明环境真的变了
 *    （例如补光灯打开），此时用新样本重新填满窗口，避免输出长时间卡在旧值。
 */
#include "data_filter.h"

static float AbsF(float v)
{
    return v < 0.0f ? -v : v;
}

void FilterInit(MovingAvgFilter *f, uint8_t window, float maxStep)
{
    uint8_t i;
    if (window == 0) {
        window = 1;
    }
    if (window > FILTER_WINDOW_MAX) {
        window = FILTER_WINDOW_MAX;
    }
    for (i = 0; i < FILTER_WINDOW_MAX; i++) {
        f->buf[i] = 0.0f;
    }
    f->sum = 0.0f;
    f->maxStep = maxStep;
    f->size = window;
    f->count = 0;
    f->head = 0;
    f->rejectRun = 0;
}

/* 用同一个值填满整个窗口 */
static void FilterReseed(MovingAvgFilter *f, float value)
{
    uint8_t i;
    for (i = 0; i < f->size; i++) {
        f->buf[i] = value;
    }
    f->sum = value * (float)f->size;
    f->count = f->size;
    f->head = 0;
    f->rejectRun = 0;
}

float FilterValue(const MovingAvgFilter *f)
{
    if (f->count == 0) {
        return 0.0f;
    }
    return f->sum / (float)f->count;
}

float FilterPush(MovingAvgFilter *f, float sample, int *rejected)
{
    if (rejected != 0) {
        *rejected = 0;
    }

    /* 异常值判断：窗口里至少有 2 个样本时均值才可信 */
    if (f->maxStep > 0.0f && f->count >= 2 && AbsF(sample - FilterValue(f)) > f->maxStep) {
        f->rejectRun++;
        if (f->rejectRun < FILTER_REJECT_LIMIT) {
            if (rejected != 0) {
                *rejected = 1;
            }
            return FilterValue(f);
        }
        /* 连续多次偏离：认定为真实阶跃，重新以新值起算 */
        FilterReseed(f, sample);
        return sample;
    }
    f->rejectRun = 0;

    /* 正常入窗：满窗时先减去即将被覆盖的最旧样本 */
    if (f->count == f->size) {
        f->sum -= f->buf[f->head];
    } else {
        f->count++;
    }
    f->buf[f->head] = sample;
    f->sum += sample;
    f->head = (uint8_t)((f->head + 1) % f->size);
    return FilterValue(f);
}
