#include "Menu.h"
#include "Menu_Motor.h"
#include "Menu_OLED.h"
#include "Menu_Servo.h"
#include "Menu_Step.h"
#include "Menu_UART.h"
#include "Menu_Ultrasonic.h"
#include "Menu_IR.h"

/* ============================================================
 * 1. 主菜单（引用外部的 PWM_L2_items、OLED_L2_items）
 * ============================================================ */
static const MenuItem menu1_items[] =
{
    { .text = "1.PWM输出",   .sub_items = PWM_L2_items,
                             .sub_count = PWM_L2_ITEM_COUNT },
    { .text = "2.OLED显示",  .sub_items = OLED_L2_items,
                             .sub_count = OLED_L2_ITEM_COUNT },
    { .text = "3.舵机控制", .page = &Servo_page},
    { .text = "4.步进电机", .page = &StepMotor_page },
    { .text = "5.串口通信", .page = &Uart_page },
    { .text = "6.超声波",   .page = &Ultrasonic_page },
    { .text = "7.红外/灰度", .page = &IR_page },
};

/* ============================================================
 * 2. 页面栈
 * ============================================================ */
typedef enum { PAGE_KIND_MENU, PAGE_KIND_FUNC } PageKind;

typedef struct
{
    PageKind kind;
    union
    {
        struct
        {
            const MenuItem *items;
            uint8_t count;
            uint8_t cursor;
            uint8_t scroll;
        } menu;
        const FuncPage *func;
    } u;
} PageStackEntry;

static PageStackEntry page_stack[PAGE_STACK_MAX];
static uint8_t         page_depth = 0;

/* ============================================================
 * 3. 公共栈操作
 * ============================================================ */
void Menu_PushFunc(const FuncPage *page)
{
    if (!page) return;
    if (page_depth + 1 >= PAGE_STACK_MAX) return;
    page_depth++;
    page_stack[page_depth].kind   = PAGE_KIND_FUNC;
    page_stack[page_depth].u.func = page;
}

void Menu_PushMenu(const MenuItem *items, uint8_t count)
{
    if (!items || count == 0) return;
    if (page_depth + 1 >= PAGE_STACK_MAX) return;
    page_depth++;
    page_stack[page_depth].kind          = PAGE_KIND_MENU;
    page_stack[page_depth].u.menu.items  = items;
    page_stack[page_depth].u.menu.count  = count;
    page_stack[page_depth].u.menu.cursor = 0;
    page_stack[page_depth].u.menu.scroll = 0;
}

static void page_pop(void)
{
    if (page_depth > 0) page_depth--;
}

/* ============================================================
 * 4. 渲染
 * ============================================================ */
static void menu_render(const MenuItem *items, uint8_t count,
                        uint8_t cursor, uint8_t scroll)
{
    for (uint8_t row = 0; row < MENU_VISIBLE_ROWS; row++)
    {
        uint8_t index = scroll + row;
        if (index >= count) break;

        uint8_t y = row * 16;
        OLED_PrintString(0, y,
                         (char *)items[index].text,
                         &font16x16,
                         (index == cursor) ? OLED_COLOR_REVERSED
                                           : OLED_COLOR_NORMAL);
    }
}

static void page_render(void)
{
    PageStackEntry *e = &page_stack[page_depth];

    if (e->kind == PAGE_KIND_MENU)
    {
        menu_render(e->u.menu.items, e->u.menu.count,
                    e->u.menu.cursor, e->u.menu.scroll);
    }
    else if (e->kind == PAGE_KIND_FUNC && e->u.func->render)
    {
        e->u.func->render();
    }
}

static void refresh_display(void)
{
    OLED_NewFrame();
    page_render();
    OLED_ShowFrame();
}

static uint16_t page_refresh_ms(void)
{
    PageStackEntry *e = &page_stack[page_depth];
    return (e->kind == PAGE_KIND_FUNC) ? e->u.func->refresh_ms : 0;
}

/* ============================================================
 * 5. 按键处理
 * ============================================================ */
static void menu_cursor_handle(Key_type key, uint8_t max, uint8_t *cursor)
{
    if (max == 0) return;
    if (key == Key_ENC_PLUS)       *cursor = (*cursor + 1) % max;
    else if (key == Key_ENC_MINUS) *cursor = (*cursor + max - 1) % max;
}

static void menu_update_scroll(uint8_t cursor, uint8_t count, uint8_t *scroll)
{
    if (cursor < *scroll)
        *scroll = cursor;
    else if (cursor >= *scroll + MENU_VISIBLE_ROWS)
        *scroll = cursor - MENU_VISIBLE_ROWS + 1;

    if (count > MENU_VISIBLE_ROWS)
    {
        if (*scroll > count - MENU_VISIBLE_ROWS)
            *scroll = count - MENU_VISIBLE_ROWS;
    }
    else
    {
        *scroll = 0;
    }
}

static void menu_handle_key(Key_type key)
{
    PageStackEntry *e = &page_stack[page_depth];
    if (e->kind != PAGE_KIND_MENU) return;

    if (key == Key_ENC_PLUS || key == Key_ENC_MINUS)
    {
        menu_cursor_handle(key, e->u.menu.count, &e->u.menu.cursor);
        menu_update_scroll(e->u.menu.cursor, e->u.menu.count, &e->u.menu.scroll);
    }
    else if (key == Key1)
    {
        const MenuItem *item = &e->u.menu.items[e->u.menu.cursor];
        if (item->page)
            Menu_PushFunc(item->page);
        else if (item->sub_items && item->sub_count > 0)
            Menu_PushMenu(item->sub_items, item->sub_count);
        else if (item->action)
            item->action();
    }
    else if (key == Key2)
    {
        page_pop();
    }
}

static void page_dispatch_key(Key_type key)
{
    PageStackEntry *e = &page_stack[page_depth];

    if (e->kind == PAGE_KIND_MENU)
    {
        menu_handle_key(key);
    }
    else if (e->kind == PAGE_KIND_FUNC)
    {
        if (key == Key2)
        {
            bool handled = (e->u.func->on_back != NULL) && e->u.func->on_back();
            if (!handled)
                page_pop();
        }
        else if (e->u.func->on_key)
        {
            e->u.func->on_key(key);
        }
    }
}

/* ============================================================
 * 6. 任务入口
 * ============================================================ */
void StartMenuTask(void *argument)
{
    (void)argument;

    Menu_Motor_Init();              /* 电机通道默认参数写入硬件一次 */
    Menu_Step_Init();               /* 初始化步进电机 */
    Menu_UART_Init();             /* 初始化串口通信 */
    Menu_Ultrasonic_Init();      /* 初始化超声波传感器 */
    Menu_IR_Init();   /* 初始化红外传感器 */

    page_stack[0].kind          = PAGE_KIND_MENU;
    page_stack[0].u.menu.items  = menu1_items;
    page_stack[0].u.menu.count  = ARRAY_SIZE(menu1_items);
    page_stack[0].u.menu.cursor = 0;
    page_stack[0].u.menu.scroll = 0;
    page_depth = 0;

    refresh_display();

    for (;;)
    {
        Key_type key = KeyNone;
        uint16_t ms = page_refresh_ms();
        uint32_t timeout = (ms == 0) ? osWaitForever : (uint32_t)ms;

        osStatus_t st = osMessageQueueGet(KeyQueueHandle, &key, NULL, timeout);

        if (st == osOK)
        {
            do
            {
                page_dispatch_key(key);
            }
            while (osMessageQueueGet(KeyQueueHandle, &key, NULL, 0) == osOK);
        }

        refresh_display();
        osDelay(1);
    }
}