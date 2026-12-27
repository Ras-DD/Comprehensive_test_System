#ifndef COMPREHENSIVE_TEST_SYSTEM_MENU_UART_H
#define COMPREHENSIVE_TEST_SYSTEM_MENU_UART_H

#include "main.h"
#include "Menu.h"

/* 串口通信功能页，供 Menu.c 主菜单直接引用 */
extern const FuncPage Uart_page;

/* 开机初始化：启动接收，默认 115200，回显关 */
void Menu_UART_Init(void);

#endif //COMPREHENSIVE_TEST_SYSTEM_MENU_UART_H
