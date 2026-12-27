#include "Menu_Servo.h"
#include "User_PWM.h"
#include <stdio.h>

/* ============================================================
 * 可调参数（要改行为只改这里）
 * ============================================================ */
#define SERVO_PERIOD_MS         20      /* 舵机频率 50Hz → 周期 20ms */
#define SERVO_DUTY_MIN_BP       250     /* 2.5%  = 250 个 0.01% */
#define SERVO_DUTY_MAX_BP       1250    /* 12.5% = 1250 个 0.01% */
#define SERVO_DUTY_INIT_BP      750     /* 7.5%  = 中位 */
#define SERVO_DUTY_STEP_BP      25      /* 0.25% = 25 个 0.01% */

/* ============================================================
 * 进度条几何（按 128x64 屏设计）
 *
 * 第 3 行 (y=32~47)：
 *   [0..71] 边框 + 内部填充
 *   [76..]  右侧数字
 * ============================================================ */
#define BAR_X           0
#define BAR_Y           32
#define BAR_W           71      /* 边框占 72px */
#define BAR_H           15      /* 边框占 16px */
#define BAR_INNER_X     1
#define BAR_INNER_Y     33
#define BAR_INNER_W     70
#define BAR_INNER_H     14
#define BAR_DIGIT_X     76      /* 右侧数字起点 */

/* ============================================================
 * 状态
 * ============================================================ */
static uint16_t s_duty_bp = SERVO_DUTY_INIT_BP;   /* 占空比，单位 0.01% */
static uint8_t  s_editing = 0;                    /* 0=浏览 1=编辑 */

/* ============================================================
 * 底层写入：把 s_duty_bp 换算成 CCR 写进硬件
 *
 * 换算关系：
 *   CCR = (ARR+1) × duty_bp / 10000
 * 例：ARR=19999（50Hz），duty_bp=750 (7.5%) → CCR=1500
 * ============================================================ */
static void servo_apply(void)
{
    User_PWM_Servo_Config();
    uint32_t arr    = __HAL_TIM_GET_AUTORELOAD(&htim1);
    uint32_t period = arr + 1;
    /* B3：period <= 65536，duty_bp <= 1250 → 乘积最大 8.2e7，32 位足够，不必上 64 位 */
    uint32_t ccr    = (period * (uint32_t)s_duty_bp) / 10000u;
    User_PWM_Servo_SetDuty(ccr);
}

/* ============================================================
 * 渲染
 * ============================================================ */
static void servo_render(void)
{
    char    line[24];
    uint32_t time_cms;
    uint32_t range;
    uint32_t cur;
    uint8_t  fill_w;

    /* 第 1 行：占空比 7.50% */
    snprintf(line, sizeof(line), "占空比:%u.%02u%%",
             (unsigned)(s_duty_bp / 100),
             (unsigned)(s_duty_bp % 100));
    OLED_PrintString(0, 0, line, &font16x16, OLED_COLOR_NORMAL);

    /* 第 2 行：高电平时间 1.50ms */
    time_cms = (uint32_t)s_duty_bp * SERVO_PERIOD_MS / 100;
    snprintf(line, sizeof(line), "高电平:%u.%02ums",
             (unsigned)(time_cms / 100),
             (unsigned)(time_cms % 100));
    OLED_PrintString(0, 16, line, &font16x16, OLED_COLOR_NORMAL);

    /* 第 3 行：进度条 + 数字 */
    OLED_DrawRectangle(BAR_X, BAR_Y, BAR_W, BAR_H, OLED_COLOR_NORMAL);

    range  = SERVO_DUTY_MAX_BP - SERVO_DUTY_MIN_BP;
    cur    = s_duty_bp - SERVO_DUTY_MIN_BP;
    fill_w = (uint8_t)(cur * BAR_INNER_W / range);
    if (fill_w > 0)
    {
        OLED_DrawFilledRectangle(BAR_INNER_X, BAR_INNER_Y,
                                 fill_w - 1, BAR_INNER_H,
                                 OLED_COLOR_NORMAL);
    }

    snprintf(line, sizeof(line), "%u.%02u%%",
             (unsigned)(s_duty_bp / 100),
             (unsigned)(s_duty_bp % 100));
    OLED_PrintString(BAR_DIGIT_X, BAR_Y, line, &font16x16, OLED_COLOR_NORMAL);

    /* 第 4 行：状态 */
    if (s_editing)
        OLED_PrintString(0, 48, "编辑中 K2退出",
                         &font16x16, OLED_COLOR_NORMAL);
    else
        OLED_PrintString(0, 48, "K1编辑 K2返回",
                         &font16x16, OLED_COLOR_NORMAL);
}

/* ============================================================
 * 按键处理
 * ============================================================ */
static void servo_on_key(Key_type key)
{
    /* ---- K1：进入编辑（编辑中 K1 无效） ---- */
    if (key == Key1)
    {
        if (!s_editing)
        {
            s_editing = 1;
            servo_apply();              /* 进编辑立即把当前值写入硬件 */
            User_PWM_Servo_Start();     /* 启动定时器输出 PWM */
        }
        return;
    }

    /* ---- 编码器：编辑状态才生效，实时修改 ---- */
    if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
    {
        if (!s_editing) return;

        int32_t delta = (key == Key_ENC_PLUS) ? SERVO_DUTY_STEP_BP
                                              : -SERVO_DUTY_STEP_BP;
        int32_t v = (int32_t)s_duty_bp + delta;

        if (v < SERVO_DUTY_MIN_BP) v = SERVO_DUTY_MIN_BP;
        if (v > SERVO_DUTY_MAX_BP) v = SERVO_DUTY_MAX_BP;
        s_duty_bp = (uint16_t)v;

        servo_apply();                  /* 实时更新硬件 */
    }
}

/* ============================================================
 * K2 拦截：
 *   编辑中 → 退出编辑，停定时器，不返回上一级
 *   非编辑 → 返回 false，让框架正常 pop 回主菜单
 * ============================================================ */
static bool servo_on_back(void)
{
    if (s_editing)
    {
        s_editing = 0;
        User_PWM_Servo_Stop();          /* 退出编辑关闭定时器 */
        return true;
    }
    return false;
}

/* ============================================================
 * 对外的功能页对象
 * ============================================================ */
const FuncPage Servo_page =
{
    .title      = "舵机控制",
    .render     = servo_render,
    .on_key     = servo_on_key,
    .on_back    = servo_on_back,
    .refresh_ms = 100,
};