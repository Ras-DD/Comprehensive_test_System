#ifndef COMPREHENSIVE_TEST_SYSTEM_MENU_MOTOR_H
#define COMPREHENSIVE_TEST_SYSTEM_MENU_MOTOR_H

#include "main.h"
#include "Menu.h"

/* 电机二级菜单根（供 Menu.c 主菜单引用） */
extern const MenuItem PWM_L2_items[];
#define PWM_L2_ITEM_COUNT 2     /* 必须和 Menu_Motor.c 里数组大小一致 */

/* ---------- 对外接口 ---------- */

/*
 * 开机初始化：把默认 PSC / ARR / CCR 写入硬件一次。
 * 目的：保证"启动"时 CCR 不为 0，波形立刻出来。
 * 之后运行中改任何参数都会自动生效，不需要再调用本函数。
 * 在 StartMenuTask 开头调用即可。
 */
void Menu_Motor_Init(void);

#endif // COMPREHENSIVE_TEST_SYSTEM_MENU_MOTOR_H