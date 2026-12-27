#include "Menu_Ultrasonic.h"
#include "User_Ultrasonic.h"
#include <stdio.h>

typedef enum
{
    ULTRA_SINGLE = 0,
    ULTRA_CONTINUOUS,
} UltraMode;

/* ============================================================
 * 滤波算法参数（单位统一为 0.1cm，避免软件浮点）
 * ============================================================ */
#define FILTER_N          3      /* 滑动平均的窗口大小 */
#define MAX_DIFF_CM       300    /* 限幅阈值：相邻两次跳跃超过 30.0cm 视为无效 */
#define MAX_OUTLIER_CNT   3      /* 连续超过阈值的次数，超过则认为是真实移动，重置滤波器 */

static UltraMode s_mode      = ULTRA_SINGLE;
static uint8_t   s_status    = 0;   /* 0=待测 1=完成 2=无回波 3=超时 4=无效 5=超量程 */

/* 滤波状态变量（单位 0.1cm） */
static int16_t   s_raw_cm    = 0;   /* 原始值（用于显示对比） */
static int16_t   s_filter_cm = 0;   /* 滤波后的平滑值 */
static int16_t   s_buf[FILTER_N];   /* 滑动平均数组 */
static uint8_t   s_buf_idx   = 0;
static uint8_t   s_buf_cnt   = 0;
static uint8_t   s_outlier_cnt = 0; /* 连续野值计数器 */

/* ============================================================
 * 复合滤波算法（限幅 + 滑动平均），纯整数，单位 0.1cm
 * ============================================================ */
static int16_t ultra_apply_filter(int16_t raw)
{
    /* 1. 如果滤波器还没准备好（第一次测），直接初始化 */
    if (s_buf_cnt == 0 && s_outlier_cnt == 0)
    {
        s_filter_cm = raw;
        s_buf[0] = raw;
        s_buf_cnt = 1;
        s_buf_idx = 1;
        return raw;
    }

    /* 2. 限幅判断（防跳变） */
    int32_t diff = (int32_t)raw - (int32_t)s_filter_cm;
    if (diff > MAX_DIFF_CM || diff < -MAX_DIFF_CM)
    {
        s_outlier_cnt++;
        /* 偶尔跳一下：丢弃，返回上次的结果 */
        if (s_outlier_cnt < MAX_OUTLIER_CNT)
        {
            return s_filter_cm;
        }
        else
        {
            /* 连续跳了好几次，说明是真的快速移动，重置滤波窗口 */
            s_buf_cnt = 0;
            s_buf_idx = 0;
            s_outlier_cnt = 0;
            s_filter_cm = raw;
            s_buf[0] = raw;
            s_buf_cnt = 1;
            s_buf_idx = 1;
            return raw;
        }
    }
    s_outlier_cnt = 0; /* 连续计数清零 */

    /* 3. 滑动平均 */
    s_buf[s_buf_idx] = raw;
    s_buf_idx = (s_buf_idx + 1) % FILTER_N;
    if (s_buf_cnt < FILTER_N) s_buf_cnt++;

    int32_t sum = 0;
    for (uint8_t i = 0; i < s_buf_cnt; i++)
    {
        sum += s_buf[i];
    }
    s_filter_cm = (int16_t)(sum / (int32_t)s_buf_cnt);

    return s_filter_cm;
}

static void ultra_measure_once(uint8_t allow_wait)
{
    uint16_t cm10;
    uint8_t ret = User_Ultrasonic_MeasureCm10(&cm10, allow_wait);

    if (ret == ULTRA_OK)
    {
        s_raw_cm = (int16_t)cm10;
        ultra_apply_filter((int16_t)cm10); /* 更新 s_filter_cm */
        s_status = 1;
    }
    else if (ret == ULTRA_ERR_NOECHO)   s_status = 2;
    else if (ret == ULTRA_ERR_TIMEOUT)  s_status = 3;
    else if (ret == ULTRA_ERR_INVALID)  s_status = 4;
    else if (ret == ULTRA_ERR_OUT_OF_RANGE) s_status = 5;
    /* ULTRA_ERR_BUSY：离上次测量不到 80ms，本次直接跳过，保留上一次的显示 */
}

static void ultra_render(void)
{
    char line[24];

    if (s_mode == ULTRA_CONTINUOUS)
        ultra_measure_once(0);   /* E4：连续模式不阻塞，间隔不够就跳过本次 */

    /* 行 1：滤波后的距离（0.1cm 整数拆成 "整数.小数" 显示） */
    if (s_status == 1)
    {
        int16_t v = s_filter_cm;
        snprintf(line, sizeof(line), "距离:%d.%dcm", (int)(v / 10), (int)(v % 10));
    }
    else
    {
        snprintf(line, sizeof(line), "距离:--.-cm");
    }
    OLED_PrintString(0, 0, line, &font16x16, OLED_COLOR_NORMAL);

    /* 行 2：状态 + 模式 */
    const char *st;
    switch (s_status)
    {
        case 0:  st = "待测";   break;
        case 1:  st = "完成";   break;
        case 2:  st = "无回波"; break;
        case 3:  st = "超时";   break;
        case 4:  st = "无效";   break;
        case 5:  st = "超量程"; break;
        default: st = "--";     break;
    }
    snprintf(line, sizeof(line), "状态:%s[%s]", st,
             (s_mode == ULTRA_CONTINUOUS) ? "连" : "单");
    OLED_PrintString(0, 16, line, &font16x16, OLED_COLOR_NORMAL);

    /* 行 3：显示原始测量值，方便和滤波后的值对比 */
    if (s_status == 1)
    {
        int16_t v = s_raw_cm;
        snprintf(line, sizeof(line), "原始:%d.%dcm", (int)(v / 10), (int)(v % 10));
        OLED_PrintString(0, 32, line, &font16x16, OLED_COLOR_NORMAL);
    }
    else
    {
        OLED_PrintString(0, 32, "原始:--.-cm", &font16x16, OLED_COLOR_NORMAL);
    }

    /* 行 4：提示 */
    if (s_mode == ULTRA_CONTINUOUS)
        OLED_PrintString(0, 48, "K1停止 K2返回", &font16x16, OLED_COLOR_NORMAL);
    else
        OLED_PrintString(0, 48, "K1测量 K2返回", &font16x16, OLED_COLOR_NORMAL);
}

static void ultra_on_key(Key_type key)
{
    if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
    {
        s_mode = (s_mode == ULTRA_SINGLE) ? ULTRA_CONTINUOUS : ULTRA_SINGLE;
        /* 模式切换时，重置滤波器 */
        s_buf_cnt = 0;
        s_outlier_cnt = 0;
        return;
    }

    if (key == Key1)
    {
        if (s_mode == ULTRA_SINGLE)
            ultra_measure_once(1);   /* 单次测量：可以等一下 80ms 间隔 */
        else
            s_mode = ULTRA_SINGLE;
    }
}

static bool ultra_on_back(void)
{
    if (s_mode == ULTRA_CONTINUOUS)
    {
        s_mode = ULTRA_SINGLE;
        return true;
    }
    return false;
}

const FuncPage Ultrasonic_page =
{
    .title      = "超声波",
    .render     = ultra_render,
    .on_key     = ultra_on_key,
    .on_back    = ultra_on_back,
    .refresh_ms = 100,
};

void Menu_Ultrasonic_Init(void)
{
    User_Ultrasonic_Init();
    s_mode        = ULTRA_SINGLE;
    s_status      = 0;
    s_buf_cnt     = 0;
    s_outlier_cnt = 0;
    s_raw_cm      = 0;
    s_filter_cm   = 0;
}