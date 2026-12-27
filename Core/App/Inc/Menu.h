#ifndef COMPREHENSIVE_TEST_SYSTEM_MENU_H
#define COMPREHENSIVE_TEST_SYSTEM_MENU_H

#include "main.h"
#include <stdbool.h>

#define PAGE_STACK_MAX      6
#define MENU_VISIBLE_ROWS   4
#define ARRAY_SIZE(a)       (sizeof(a) / sizeof((a)[0]))

typedef struct MenuItem MenuItem;
typedef struct FuncPage FuncPage;

struct FuncPage
{
    const char *title;
    void (*render)(void);           // 只往帧缓冲填内容
    void (*on_key)(Key_type key);   // 页面自己按键处理（Key2 由框架统一返回）
    bool (*on_back)(void); //返回 true 表示"我已处理 K2，不要 pop
    uint16_t refresh_ms;            // 0 = 只按键刷新；>0 = 每 N ms 自动刷新
};

struct MenuItem
{
    const char *text; // 菜单项文本
    const MenuItem *sub_items; // 子菜单指针数组
    uint8_t sub_count; // 子菜单数量
    void (*action)(void); // 点击回调函数
    const FuncPage *page; // 跳转页面指针
};

/* ---------- 供各模块功能页内部“主动跳转”使用 ---------- */
void Menu_PushFunc(const FuncPage *page);
void Menu_PushMenu(const MenuItem *items, uint8_t count);

/* ---------- 任务入口 ---------- */
void StartMenuTask(void *argument);

#endif //COMPREHENSIVE_TEST_SYSTEM_MENU_H
