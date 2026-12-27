#include "Menu_Step.h"
#include "User_PWM.h"
#include <stdio.h>

/* ============================================================
 * 可调参数（要改行为只改这里）
 * ============================================================ */
#define STEP_FREQ_MIN       100     /* Hz 下限，太低电机抖动明显 */
#define STEP_FREQ_MAX       50000    /* Hz 上限，开环先保守 */
#define STEP_FREQ_INIT      500     /* 默认启动频率，安全起步 */

/* ============================================================
 * 状态
 * ============================================================ */
typedef enum
{
    STEP_BROWSE = 0,
    STEP_EDIT_SPEED,
} StepState;

static StepState s_state      = STEP_BROWSE;
static uint8_t   s_sel        = 0;               /* 0=速度 1=方向 2=使能 */
static uint32_t  s_freq       = STEP_FREQ_INIT;
static uint32_t  s_freq_saved = STEP_FREQ_INIT;
static uint8_t   s_dir        = 0;               /* 0=正转 1=反转 */
static uint8_t   s_enable     = 0;

/*
 * 编码器步进自适应：
 *   低速区 10Hz（细调）
 *   中速区 50Hz
 *   高速区 100Hz（快调）
 * 避免从 500 拧到 5000 要拧上百下。
 */
static uint32_t step_freq_step(void)
{
    if (s_freq < 500)
        return 10;
    if (s_freq < 2000)
        return 50;
    return 100;
}

/* ============================================================
 * 渲染
 * ============================================================ */
static void step_render(void)
{
    char line[24];
    int editing = (s_state == STEP_EDIT_SPEED);

    /* 第 1 行：速度 */
    snprintf(line, sizeof(line), "速度:%luHz%s",
             (unsigned long)s_freq, editing ? "<-" : "");
    OLED_PrintString(0, 0, line, &font16x16,
                     (editing || s_sel == 0) ? OLED_COLOR_REVERSED
                                             : OLED_COLOR_NORMAL);

    /* 第 2 行：方向（失能时才允许切，视觉上给个提示） */
    snprintf(line, sizeof(line), "方向:%s%s",
             s_dir ? "反转" : "正转",
             (s_enable && !editing && s_sel == 1) ? " 需停" : "");// 步进电机使能时，方向切换需要先停止
    OLED_PrintString(0, 16, line, &font16x16,
                     (!editing && s_sel == 1) ? OLED_COLOR_REVERSED
                                              : OLED_COLOR_NORMAL);

    /* 第 3 行：使能 */
    snprintf(line, sizeof(line), "使能:%s", s_enable ? "开" : "关");
    OLED_PrintString(0, 32, line, &font16x16,
                     (!editing && s_sel == 2) ? OLED_COLOR_REVERSED
                                              : OLED_COLOR_NORMAL);

    /* 第 4 行：提示 */
    const char *hint = editing ? "K1确认 K2取消" : "K1操作 K2返回";
    OLED_PrintString(0, 48, (char *)hint, &font16x16, OLED_COLOR_NORMAL);
}

/* ============================================================
 * 按键处理
 * ============================================================ */
static void step_on_key(Key_type key)
{
    /* ---- 编辑速度 ---- */
    if (s_state == STEP_EDIT_SPEED)
    {
        if (key == Key_ENC_PLUS)
        {
            uint32_t v = s_freq + step_freq_step();
            if (v > STEP_FREQ_MAX)
                v = STEP_FREQ_MAX;
            s_freq = v;
            User_PWM_StepMotor_SetFreq(s_freq);   /* 实时生效 = 手动加速 */
        }
        else if (key == Key_ENC_MINUS)
        {
            uint32_t st = step_freq_step();
            uint32_t v  = (s_freq > STEP_FREQ_MIN + st)
                          ? s_freq - st : STEP_FREQ_MIN;
            s_freq = v;
            User_PWM_StepMotor_SetFreq(s_freq);
        }
        else if (key == Key1)
        {
            s_state = STEP_BROWSE;
        }
        return;
    }

    /* ---- 浏览：选行 ---- */
    if (key == Key_ENC_PLUS)
    {
        s_sel = (s_sel + 1) % 3;
        return;
    }
    if (key == Key_ENC_MINUS)
    {
        s_sel = (s_sel + 2) % 3;
        return;
    }

    /* ---- 浏览：K1 分派 ---- */
    if (key == Key1)
    {
        if (s_sel == 0)
        {
            /* 进编辑前先写一次硬件，保证显示与实际一致
               （防止 TIM1 被舵机改过 ARR 后没同步） */
            User_PWM_StepMotor_SetFreq(s_freq);
            s_freq_saved = s_freq;
            s_state      = STEP_EDIT_SPEED;
        }
        else if (s_sel == 1)
        {
            /* 运行中禁止换向 */
            if (!s_enable)
            {
                s_dir = !s_dir;
                User_PWM_StepMotor_SetDir(s_dir);
            }
        }
        else if (s_sel == 2)
        {
            s_enable = !s_enable;
            if (s_enable)
            {
                /* 启动前把 ARR 写成当前频率，防止被舵机占过 */
                User_PWM_StepMotor_SetFreq(s_freq);
                User_PWM_StepMotor_Enable(1);
                User_PWM_StepMotor_Start();
            }
            else
            {
                User_PWM_StepMotor_Stop();
                User_PWM_StepMotor_Enable(0);
            }
        }
    }
}

/* ============================================================
 * K2 拦截
 *   1) 编辑中：恢复原频率并写回硬件，返回 true（不 pop）
 *   2) 使能开着：先停电机失能，返回 true（第一次 K2 只停）
 *   3) 其他：返回 false，框架正常 pop
 * ============================================================ */
static bool step_on_back(void)
{
    if (s_state == STEP_EDIT_SPEED)
    {
        s_freq  = s_freq_saved;
        s_state = STEP_BROWSE;
        User_PWM_StepMotor_SetFreq(s_freq);   /* 显示与硬件同步恢复 */
        return true;
    }

    if (s_enable)
    {
        s_enable = 0;
        User_PWM_StepMotor_Stop();
        User_PWM_StepMotor_Enable(0);
        return true;
    }

    return false;
}

/* ============================================================
 * 对外功能页对象
 * ============================================================ */
const FuncPage StepMotor_page =
{
    .title      = "步进电机",
    .render     = step_render,
    .on_key     = step_on_key,
    .on_back    = step_on_back,
    .refresh_ms = 100,
};

/* ============================================================
 * 开机初始化
 * ============================================================ */
void Menu_Step_Init(void)
{
    User_PWM_StepMotor_Stop();
    User_PWM_StepMotor_Enable(0);
    User_PWM_StepMotor_SetDir(0);
    s_state  = STEP_BROWSE;
    s_sel    = 0;
    s_freq   = STEP_FREQ_INIT;
    s_dir    = 0;
    s_enable = 0;
}