#ifndef COMPREHENSIVE_TEST_SYSTEM_MENU_STEP_H
#define COMPREHENSIVE_TEST_SYSTEM_MENU_STEP_H

#include "main.h"
#include "Menu.h"

extern const FuncPage StepMotor_page;

void Menu_Step_Init(void);     /* 开机把 EN 失能、DIR 默认，防止上电乱动 */

/* 步进电机控制功能页，供 Menu.c 主菜单直接引用 */
extern const FuncPage StepMotor_page;

#endif //COMPREHENSIVE_TEST_SYSTEM_MENU_STEP_H
