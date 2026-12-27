#include "Menu_Motor.h"
#include <stdio.h>

#define SYS_TIMER_CLOCK  (72000000UL)

/* ============================================================
 * 0. 底层方向接口声明（需在 User_PWM.c 中实现）
 * 参数 dir: 0-制动(滑行/刹车), 1-正转, 2-反转
 * ============================================================ */
extern void User_PWM_Motor_SetDirection(uint8_t dir);
extern void User_PWM_ParamPWM_SetDirection(uint8_t dir);

#define DIR_BRAKE 0
#define DIR_FWD   1
#define DIR_REV   2

/* ============================================================
 * 1. 底层接口 —— PWM通道封装（保持不变）
 * ============================================================ */
static uint32_t MotorPWM_GetAutoReload(void) { return User_PWM_MotorAndParamPWM_GetAutoReload(); }
static void MotorPWM_SetPrescaler(uint16_t psc) { User_PWM_Motor_SetPrescaler(psc); }
static void MotorPWM_SetAutoReload(uint16_t arr) { User_PWM_Motor_SetAutoReload(arr); }
static void MotorPWM_Start(void) { User_PWM_Motor_Start(); }
static void MotorPWM_Stop(void)  { User_PWM_Motor_Stop(); }

static void MotorPWM_SetDuty(uint16_t duty_percent)
{
    uint32_t arr = MotorPWM_GetAutoReload();
    uint32_t ccr = ((arr + 1u) * (uint32_t)duty_percent) / 100u;
    if (ccr > arr + 1u) ccr = arr + 1u;
    User_PWM_Motor_SetDuty(ccr, ccr);
}

static void ParamPWM_Start(void) { User_PWM_ParamPWM_Start(); }
static void ParamPWM_Stop(void)  { User_PWM_ParamPWM_Stop(); }

static void ParamPWM_SetDuty(uint8_t duty_percent)
{
    uint32_t arr = MotorPWM_GetAutoReload();
    uint32_t ccr = ((arr + 1u) * (uint32_t)duty_percent) / 100u;
    if (ccr > arr + 1u) ccr = arr + 1u;
    User_PWM_ParamPWM_SetDuty(ccr, ccr);
}

/* ============================================================
 * 2. 全局状态（完全共享，实现联动）
 * ============================================================ */
static uint32_t g_pwm_psc_div = 72;
static uint32_t g_pwm_arr_cnt = 1000;

/* 共享参数 */
static uint8_t  g_shared_duty = 50;     // 占空比 0~100
static uint8_t  g_shared_on   = 0;      // 启停
static uint8_t  g_shared_dir  = DIR_FWD;// 方向 (正转/反转/制动)

/* 统一应用硬件状态的函数：只要状态变了，就调它 */
static void apply_hardware_state(void)
{
    // 1. 同步设置两路方向（如果在PWM页开关，底层也要确保方向状态是对的）
    User_PWM_Motor_SetDirection(g_shared_dir);
    User_PWM_ParamPWM_SetDirection(g_shared_dir);

    // 2. 同步设置两路占空比
    MotorPWM_SetDuty(g_shared_duty);
    ParamPWM_SetDuty(g_shared_duty);

    // 3. 同步启停控制
    if (g_shared_on) {
        MotorPWM_Start();
        ParamPWM_Start();
    } else {
        MotorPWM_Stop();
        ParamPWM_Stop();
    }
}

/* ============================================================
 * 3. 频率设置页（两个通道共用，代码保持不变）
 * ============================================================ */
typedef enum { PWM_FREQ_BROWSE = 0, PWM_FREQ_EDIT } PwmFreqState;
static uint8_t      g_freq_sel       = 0;
static PwmFreqState g_freq_state     = PWM_FREQ_BROWSE;
static uint32_t     g_freq_saved_psc = 0;
static uint32_t     g_freq_saved_arr = 0;

static void pwm_freq_apply(void)
{
    MotorPWM_SetPrescaler((uint16_t)(g_pwm_psc_div - 1));
    MotorPWM_SetAutoReload((uint16_t)(g_pwm_arr_cnt - 1));
    apply_hardware_state(); // 频率改变后，按新的ARR重算两路占空比并刷新硬件
}

static uint32_t pwm_freq_calc(void)
{
    if (g_pwm_psc_div == 0 || g_pwm_arr_cnt == 0) return 0;
    uint32_t div = SYS_TIMER_CLOCK / g_pwm_psc_div;
    return div / g_pwm_arr_cnt;
}

static void pwm_freq_render(void)
{
    char line[24];
    int editing = (g_freq_state == PWM_FREQ_EDIT);

    snprintf(line, sizeof(line), "分频:%u%s", (unsigned)g_pwm_psc_div, (editing && g_freq_sel == 0) ? "*" : "");
    OLED_PrintString(0, 0, line, &font16x16, (g_freq_sel == 0) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    snprintf(line, sizeof(line), "计数:%u%s", (unsigned)g_pwm_arr_cnt, (editing && g_freq_sel == 1) ? "*" : "");
    OLED_PrintString(0, 16, line, &font16x16, (g_freq_sel == 1) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    snprintf(line, sizeof(line), "频率:%uHz", (unsigned)pwm_freq_calc());
    OLED_PrintString(0, 32, line, &font16x16, OLED_COLOR_NORMAL);

    const char *hint = editing ? "K1确认 K2取消" : "K1编辑 K2返回";
    OLED_PrintString(0, 48, (char *)hint, &font16x16, OLED_COLOR_NORMAL);
}

static void pwm_freq_on_key(Key_type key)
{
    if (g_freq_state == PWM_FREQ_BROWSE)
    {
        if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
            g_freq_sel = (g_freq_sel == 0) ? 1 : 0;
        else if (key == Key1)
        {
            g_freq_saved_psc = g_pwm_psc_div;
            g_freq_saved_arr = g_pwm_arr_cnt;
            g_freq_state     = PWM_FREQ_EDIT;
        }
        return;
    }

    int32_t step = 0;
    if (key == Key_ENC_PLUS)  step = +1;
    if (key == Key_ENC_MINUS) step = -1;

    if (step != 0)
    {
        if (g_freq_sel == 0) {
            int32_t v = (int32_t)g_pwm_psc_div + step;
            if (v < 1) v = 1; if (v > 65536) v = 65536;
            g_pwm_psc_div = (uint32_t)v;
        } else {
            int32_t v = (int32_t)g_pwm_arr_cnt + step;
            if (v < 1) v = 1; if (v > 65536) v = 65536;
            g_pwm_arr_cnt = (uint32_t)v;
        }
    }
    else if (key == Key1)
    {
        pwm_freq_apply();
        g_freq_state = PWM_FREQ_BROWSE;
    }
}

static bool pwm_freq_on_back(void)
{
    if (g_freq_state == PWM_FREQ_EDIT)
    {
        g_pwm_psc_div = g_freq_saved_psc;
        g_pwm_arr_cnt = g_freq_saved_arr;
        g_freq_state  = PWM_FREQ_BROWSE;
        return true;
    }
    return false;
}

static const FuncPage pwm_freq_page = {
    .title = "频率设置", .render = pwm_freq_render, .on_key = pwm_freq_on_key, .on_back = pwm_freq_on_back, .refresh_ms = 200,
};


/* ============================================================
 * 4. 电机测试页（包含方向，4项）
 * ============================================================ */
typedef enum { PAGE_BROWSE = 0, PAGE_EDIT_DUTY } PageState;

static PageState g_motor_state      = PAGE_BROWSE;
static uint8_t   g_motor_sel        = 0; // 0=频率, 1=占空比, 2=方向, 3=输出
static uint8_t   g_motor_duty_saved = 50;

static void pwm_motor_render(void)
{
    char line[24];
    uint32_t freq = pwm_freq_calc();
    int editing = (g_motor_state == PAGE_EDIT_DUTY);

    // 0行：频率
    snprintf(line, sizeof(line), "电机频率:%luHz", (unsigned long)freq);
    OLED_PrintString(0, 0, line, &font16x16, (!editing && g_motor_sel == 0) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 16行：占空比
    snprintf(line, sizeof(line), "占空比:%u%%%s", (unsigned)g_shared_duty, editing ? "<-" : "");
    OLED_PrintString(0, 16, line, &font16x16, (editing || g_motor_sel == 1) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 32行：方向
    const char *dir_str = (g_shared_dir == DIR_FWD) ? "正转" : ((g_shared_dir == DIR_REV) ? "反转" : "制动");
    snprintf(line, sizeof(line), "方向:%s", dir_str);
    OLED_PrintString(0, 32, line, &font16x16, (!editing && g_motor_sel == 2) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 48行：输出开关
    snprintf(line, sizeof(line), "输出:%s", g_shared_on ? "开" : "关");
    OLED_PrintString(0, 48, line, &font16x16, (!editing && g_motor_sel == 3) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);
}

static void pwm_motor_on_key(Key_type key)
{
    if (g_motor_state == PAGE_EDIT_DUTY)
    {
        if (key == Key_ENC_PLUS && g_shared_duty < 100)
            g_shared_duty++;
        else if (key == Key_ENC_MINUS && g_shared_duty > 0)
            g_shared_duty--;
        else if (key == Key1)
        {
            apply_hardware_state(); // 确认修改占空比
            g_motor_state = PAGE_BROWSE;
        }
        return;
    }

    // 浏览模式（4项循环）
    if (key == Key_ENC_PLUS)
        g_motor_sel = (g_motor_sel + 1) % 4;
    else if (key == Key_ENC_MINUS)
        g_motor_sel = (g_motor_sel + 3) % 4;
    else if (key == Key1)
    {
        if (g_motor_sel == 0)
            Menu_PushFunc(&pwm_freq_page);
        else if (g_motor_sel == 1)
        {
            g_motor_duty_saved = g_shared_duty;
            g_motor_state      = PAGE_EDIT_DUTY;
        }
        else if (g_motor_sel == 2) // 切换方向
        {
            if (g_shared_dir == DIR_FWD) g_shared_dir = DIR_REV;
            else if (g_shared_dir == DIR_REV) g_shared_dir = DIR_BRAKE;
            else g_shared_dir = DIR_FWD;

            apply_hardware_state(); // 立即同步到两路硬件
        }
        else if (g_motor_sel == 3) // 切换输出
        {
            g_shared_on = !g_shared_on;
            apply_hardware_state();
        }
    }
}

static bool pwm_motor_on_back(void)
{
    if (g_motor_state == PAGE_EDIT_DUTY)
    {
        g_shared_duty = g_motor_duty_saved;
        g_motor_state = PAGE_BROWSE;
        return true;
    }
    return false;
}

static const FuncPage pwm_motor_page = {
    .title = "电机测试", .render = pwm_motor_render, .on_key = pwm_motor_on_key, .on_back = pwm_motor_on_back, .refresh_ms = 200,
};


/* ============================================================
 * 5. PWM测试页（无方向，3项）
 * ============================================================ */
static PageState g_param_state      = PAGE_BROWSE;
static uint8_t   g_param_sel        = 0; // 0=频率, 1=占空比, 2=输出
static uint8_t   g_param_duty_saved = 50;

static void pwm_param_render(void)
{
    char line[24];
    uint32_t freq = pwm_freq_calc();
    int editing = (g_param_state == PAGE_EDIT_DUTY);

    // 0行：频率
    snprintf(line, sizeof(line), "PWM频率:%luHz", (unsigned long)freq);
    OLED_PrintString(0, 0, line, &font16x16, (!editing && g_param_sel == 0) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 16行：占空比
    snprintf(line, sizeof(line), "占空比:%u%%%s", (unsigned)g_shared_duty, editing ? "<-" : "");
    OLED_PrintString(0, 16, line, &font16x16, (editing || g_param_sel == 1) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 32行：输出开关
    snprintf(line, sizeof(line), "输出:%s", g_shared_on ? "开" : "关");
    OLED_PrintString(0, 32, line, &font16x16, (!editing && g_param_sel == 2) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    // 48行：留空 (不再有提示行)
}

static void pwm_param_on_key(Key_type key)
{
    if (g_param_state == PAGE_EDIT_DUTY)
    {
        if (key == Key_ENC_PLUS && g_shared_duty < 100)
            g_shared_duty++;
        else if (key == Key_ENC_MINUS && g_shared_duty > 0)
            g_shared_duty--;
        else if (key == Key1)
        {
            apply_hardware_state(); // 确认修改占空比
            g_param_state = PAGE_BROWSE;
        }
        return;
    }

    // 浏览模式（3项循环）
    if (key == Key_ENC_PLUS)
        g_param_sel = (g_param_sel + 1) % 3;
    else if (key == Key_ENC_MINUS)
        g_param_sel = (g_param_sel + 2) % 3;
    else if (key == Key1)
    {
        if (g_param_sel == 0)
            Menu_PushFunc(&pwm_freq_page);
        else if (g_param_sel == 1)
        {
            g_param_duty_saved = g_shared_duty;
            g_param_state      = PAGE_EDIT_DUTY;
        }
        else if (g_param_sel == 2) // 切换输出
        {
            g_shared_on = !g_shared_on;
            apply_hardware_state();
        }
    }
}

static bool pwm_param_on_back(void)
{
    if (g_param_state == PAGE_EDIT_DUTY)
    {
        g_shared_duty = g_param_duty_saved;
        g_param_state = PAGE_BROWSE;
        return true;
    }
    return false;
}

static const FuncPage pwm_param_page = {
    .title = "PWM测试", .render = pwm_param_render, .on_key = pwm_param_on_key, .on_back = pwm_param_on_back, .refresh_ms = 200,
};

/* ============================================================
 * 6. 菜单项配置与初始化
 * ============================================================ */
const MenuItem PWM_L2_items[] =
{
    { .text = "电机测试", .page = &pwm_motor_page },
    { .text = "PWM测试",  .page = &pwm_param_page },
};

_Static_assert(sizeof(PWM_L2_items) / sizeof(PWM_L2_items[0]) == PWM_L2_ITEM_COUNT, "PWM_L2_ITEM_COUNT 与实际数组大小不一致");

void Menu_Motor_Init(void)
{
    MotorPWM_SetPrescaler((uint16_t)(g_pwm_psc_div - 1));
    MotorPWM_SetAutoReload((uint16_t)(g_pwm_arr_cnt - 1));

    // 初始化时默认停止
    g_shared_on = 0;
    apply_hardware_state();
}