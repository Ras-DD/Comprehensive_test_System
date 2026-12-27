#include "Menu_UART.h"
#include "User_UART.h"
#include <stdio.h>

/* 波特率档位表（编码器切换，不手输数字） */
static const uint32_t s_baud_table[] =
{
    1200, 2400, 4800, 9600, 19200, 38400,
    57600, 115200, 230400, 460800, 921600,
};
#define BAUD_COUNT  (sizeof(s_baud_table) / sizeof(s_baud_table[0]))

static uint8_t baud_index_of(uint32_t baud)
{
    for (uint8_t i = 0; i < BAUD_COUNT; i++)
        if (s_baud_table[i] == baud) return i;
    return 0;
}

/* ============================================================
 * 状态
 * ============================================================ */
typedef enum
{
    UART_BROWSE = 0,
    UART_EDIT_BAUD,
} UartState;

static UartState s_state      = UART_BROWSE;
static uint8_t   s_sel        = 0;   /* 0=波特率 1=发送 2=回显 */
static uint8_t   s_baud_idx   = 0;
static uint8_t   s_baud_saved = 0;
static uint32_t  s_tx_count   = 0;

/* ============================================================
 * 渲染
 * ============================================================ */
static void uart_render(void)
{
    char line[24];
    int editing = (s_state == UART_EDIT_BAUD);

    /* 第 1 行：波特率 */
    snprintf(line, sizeof(line), "波特率:%lu%s",
             (unsigned long)s_baud_table[s_baud_idx],
             editing ? "<-" : "");
    OLED_PrintString(0, 0, line, &font16x16,
                     (editing || s_sel == 0) ? OLED_COLOR_REVERSED
                                             : OLED_COLOR_NORMAL);

    /* 第 2 行：发送测试 */
    snprintf(line, sizeof(line), "发送:%lu次", (unsigned long)s_tx_count);
    OLED_PrintString(0, 16, line, &font16x16,
                     (!editing && s_sel == 1) ? OLED_COLOR_REVERSED
                                              : OLED_COLOR_NORMAL);

    /* 第 3 行：回显 */
    snprintf(line, sizeof(line), "回显:%s",
             User_UART_GetEcho() ? "开" : "关");
    OLED_PrintString(0, 32, line, &font16x16,
                     (!editing && s_sel == 2) ? OLED_COLOR_REVERSED
                                              : OLED_COLOR_NORMAL);

    /* 第 4 行：编辑提示 或 RX 状态 */
    if (editing)
    {
        OLED_PrintString(0, 48, "K1确认 K2取消", &font16x16, OLED_COLOR_NORMAL);
    }
    else
    {
        uint16_t cnt = User_UART_GetRxCount();
        if (cnt == 0)
            snprintf(line, sizeof(line), "RX:0B");
        else
            snprintf(line, sizeof(line), "RX:%uB 末:%02X",
                     cnt, User_UART_GetLastByte());
        OLED_PrintString(0, 48, line, &font16x16, OLED_COLOR_NORMAL);
    }
}

/* ============================================================
 * 按键
 * ============================================================ */
static void uart_on_key(Key_type key)
{
    /* ---- 编辑波特率 ---- */
    if (s_state == UART_EDIT_BAUD)
    {
        if (key == Key_ENC_PLUS)
            s_baud_idx = (s_baud_idx + 1) % BAUD_COUNT;
        else if (key == Key_ENC_MINUS)
            s_baud_idx = (s_baud_idx + BAUD_COUNT - 1) % BAUD_COUNT;
        else if (key == Key1)
        {
            if (User_UART_SetBaudrate(s_baud_table[s_baud_idx]) == 0)
                s_state = UART_BROWSE;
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
            s_baud_saved = s_baud_idx;
            s_state      = UART_EDIT_BAUD;
        }
        else if (s_sel == 1)
        {
            char buf[32];
            s_tx_count++;
            snprintf(buf, sizeof(buf), "UART Test #%lu\r\n",
                     (unsigned long)s_tx_count);
            User_UART_SendString(buf);
        }
        else if (s_sel == 2)
        {
            User_UART_SetEcho(!User_UART_GetEcho());
        }
    }
}

/* ============================================================
 * K2 拦截：编辑中取消并恢复
 * ============================================================ */
static bool uart_on_back(void)
{
    if (s_state == UART_EDIT_BAUD)
    {
        s_baud_idx = s_baud_saved;
        s_state    = UART_BROWSE;
        return true;
    }
    return false;
}

/* ============================================================
 * 对外功能页对象
 * ============================================================ */
const FuncPage Uart_page =
{
    .title      = "串口通信",
    .render     = uart_render,
    .on_key     = uart_on_key,
    .on_back    = uart_on_back,
    .refresh_ms = 200,
};

/* ============================================================
 * 开机初始化
 * ============================================================ */
void Menu_UART_Init(void)
{
    User_UART_Init();
    s_state      = UART_BROWSE;
    s_sel        = 0;
    s_baud_idx   = baud_index_of(User_UART_GetBaudrate());
    s_baud_saved = s_baud_idx;
    s_tx_count   = 0;
}

void StartUartEchoTask(void *argument) {
    for (;;) {
        if (User_UART_GetEcho()) {   // 回显开着才处理
            User_UART_PollEcho();
        }
        osDelay(2);                  // 2ms 轮询一次，足够跟上 115200
    }
}