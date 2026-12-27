// Menu_IR.c
#include "Menu_IR.h"
#include "User_IR.h"
#include <stdio.h>

typedef enum
{
    IR_BROWSE = 0,
    IR_EDIT_POLARITY,
} IRState;

typedef enum
{
    POLARITY_LOW_TRIGGER = 0,  /* 遇到障碍物/黑线输出低电平 (常见) */
    POLARITY_HIGH_TRIGGER,     /* 遇到障碍物/黑线输出高电平 */
} IRPolarity;

static IRState    s_state     = IR_BROWSE;
static uint8_t    s_sel       = 0;    /* 0=计数器 1=极性 */
static uint32_t   s_count     = 0;
static IRPolarity s_polarity  = POLARITY_LOW_TRIGGER;
static uint8_t    s_last_trig = 0;
static uint8_t    s_level     = 1;

/* 判断当前是否处于触发状态 */
static uint8_t ir_is_triggered(uint8_t level)
{
    if (s_polarity == POLARITY_LOW_TRIGGER)
        return (level == 0) ? 1 : 0;
    else
        return (level == 1) ? 1 : 0;
}

static void ir_render(void)
{
    /* 32 字节：第 3 行 "极性:低电平触发<-" 需要 30+1 字节 */
    char line[32];
    int editing = (s_state == IR_EDIT_POLARITY);

    /* 获取消抖后的最新电平 */
    s_level = User_IR_GetDebouncedLevel();
    uint8_t trig = ir_is_triggered(s_level);

    /* 上升沿检测：空闲 -> 触发 时，计数器 +1 */
    if (trig && !s_last_trig)
    {
        s_count++;
    }
    s_last_trig = trig;

    /* 第 1 行：物理电平 + 业务状态 */
    const char *st_str = trig ? "触发" : "空闲";
    snprintf(line, sizeof(line), "电平:%s(%d) %s",
             s_level ? "高" : "低", s_level, st_str);
    OLED_PrintString(0, 0, line, &font16x16, OLED_COLOR_NORMAL);

    /* 第 2 行：触发次数 */
    snprintf(line, sizeof(line), "次数:%lu", (unsigned long)s_count);
    OLED_PrintString(0, 16, line, &font16x16,
                     (!editing && s_sel == 0) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    /* 第 3 行：极性设置 */
    const char *pol_str = (s_polarity == POLARITY_LOW_TRIGGER) ? "低电平触发" : "高电平触发";
    snprintf(line, sizeof(line), "极性:%s%s", pol_str, editing ? "<-" : "");
    OLED_PrintString(0, 32, line, &font16x16,
                     (editing || s_sel == 1) ? OLED_COLOR_REVERSED : OLED_COLOR_NORMAL);

    /* 第 4 行：操作提示 */
    if (editing)
        OLED_PrintString(0, 48, "K1确认 K2取消", &font16x16, OLED_COLOR_NORMAL);
    else
        OLED_PrintString(0, 48, "K1操作 K2返回", &font16x16, OLED_COLOR_NORMAL);
}

static void ir_on_key(Key_type key)
{
    /* ---- 编辑极性 ---- */
    if (s_state == IR_EDIT_POLARITY)
    {
        if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
        {
            s_polarity = (s_polarity == POLARITY_LOW_TRIGGER) ? POLARITY_HIGH_TRIGGER : POLARITY_LOW_TRIGGER;
        }
        else if (key == Key1)
        {
            s_state = IR_BROWSE;
            /* 切换极性后，同步当前边沿状态，防止误加计数 */
            s_last_trig = ir_is_triggered(s_level);
        }
        return;
    }

    /* ---- 浏览模式 ---- */
    if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
    {
        s_sel = (s_sel + 1) % 2;
        return;
    }

    if (key == Key1)
    {
        if (s_sel == 0)
        {
            s_count = 0;  /* 清空计数 */
        }
        else if (s_sel == 1)
        {
            s_state = IR_EDIT_POLARITY; /* 进入极性编辑 */
        }
    }
}

static bool ir_on_back(void)
{
    if (s_state == IR_EDIT_POLARITY)
    {
        s_state = IR_BROWSE;
        return true;
    }
    return false;
}

const FuncPage IR_page =
{
    .title      = "红外/灰度",
    .render     = ir_render,
    .on_key     = ir_on_key,
    .on_back    = ir_on_back,
    .refresh_ms = 50,   /* 50ms 刷新一次，手感极佳 */
};

void Menu_IR_Init(void)
{
    User_IR_Init();
    s_state     = IR_BROWSE;
    s_sel       = 0;
    s_count     = 0;
    s_polarity  = POLARITY_LOW_TRIGGER;
    s_last_trig = 0;
}