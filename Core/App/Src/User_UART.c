#include "User_UART.h"
#include <string.h>

#define UART_RX_RING_SIZE 128
static volatile uint8_t  s_ring[UART_RX_RING_SIZE];
static volatile uint16_t s_head = 0, s_tail = 0;  // head=写(中断), tail=读(任务)

extern UART_HandleTypeDef UART_TEST_HANDLE;

/* 收发状态 */
static uint8_t           s_rx_byte   = 0;
static volatile uint16_t s_rx_count  = 0;
static volatile uint8_t  s_last_byte = 0;
static volatile uint8_t  s_echo      = 0;
static uint32_t          s_baud      = UART_TEST_BAUD_DEF;

/* 发送互斥：主任务和中断回显都会发，用自旋锁串行化 */
static volatile uint8_t s_tx_busy = 0;

static void user_uart_start_rx(void)
{
    HAL_UART_Receive_IT(&UART_TEST_HANDLE, &s_rx_byte, 1);
}

/* 优化（B4）：删掉了未被调用的 user_uart_send_byte_locked()，
 * 回显现在统一走任务里的 User_UART_PollEcho()。 */

void User_UART_Init(void)
{
    s_rx_count  = 0;
    s_last_byte = 0;
    s_echo      = 0;
    s_tx_busy   = 0;
    s_baud      = UART_TEST_HANDLE.Init.BaudRate;
    user_uart_start_rx();
}

uint8_t User_UART_SetBaudrate(uint32_t baud)
{
    if (baud == s_baud) return 0;
    if (baud < UART_TEST_BAUD_MIN || baud > UART_TEST_BAUD_MAX) return 1;

    HAL_UART_Abort(&UART_TEST_HANDLE);
    UART_TEST_HANDLE.Init.BaudRate = baud;
    if (HAL_UART_Init(&UART_TEST_HANDLE) != HAL_OK) return 1;

    s_baud = baud;
    user_uart_start_rx();
    return 0;
}

uint32_t User_UART_GetBaudrate(void) { return s_baud; }

/* ---- D4：发送超时改成有界值 ----
 * 原来用 HAL_MAX_DELAY 死等，插错串口/线被拔就一直卡在发送里。
 * 单字节最多等 20ms；字符串按波特率算"发完这些字节要多久"再加 20ms 余量，
 * 1200bps 发 32 字节也不会被误判超时。
 */
#define UART_TX_TIMEOUT_MIN_MS   20u

static uint32_t user_uart_tx_timeout(uint32_t nbytes, uint32_t baud)
{
    if (baud == 0) baud = UART_TEST_BAUD_DEF;
    /* 1 字节 10 bit（起始+8数据+停止），放大到 ms 再补 20ms */
    uint32_t ms = (nbytes * 10u * 1000u) / baud + UART_TX_TIMEOUT_MIN_MS;
    return ms;
}

void User_UART_SendByte(uint8_t b)
{
    while (s_tx_busy) { /* spin */ }
    s_tx_busy = 1;
    (void)HAL_UART_Transmit(&UART_TEST_HANDLE, &b, 1, UART_TX_TIMEOUT_MIN_MS);
    s_tx_busy = 0;
}

void User_UART_SendString(const char *s)
{
    if (s == NULL)
    {
        return;
    }
    uint32_t len = (uint32_t)strlen(s);
    if (len > 255u) len = 255u;      /* 保持原来的 uint16_t 长度语义不变 */

    while (s_tx_busy) { /* spin */ }
    s_tx_busy = 1;
    (void)HAL_UART_Transmit(&UART_TEST_HANDLE, (uint8_t *)s,
                            (uint16_t)len, user_uart_tx_timeout(len, s_baud));
    s_tx_busy = 0;
}

uint16_t User_UART_GetRxCount(void)
{
    return s_rx_count;
}

uint8_t  User_UART_GetLastByte(void)
{
    return s_last_byte;
}

void     User_UART_ClearRxCount(void)
{
    s_rx_count = 0;
}

void     User_UART_SetEcho(uint8_t on)
{
    s_echo = on;
}

uint8_t  User_UART_GetEcho(void)
{
    return s_echo;
}

// 中断里只做这个
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    uint16_t next = (s_head + 1) % UART_RX_RING_SIZE;
    if (next != s_tail)
    {          // 缓冲未满
        s_ring[s_head] = s_rx_byte;
        s_head = next;
    }
    s_rx_count++;
    s_last_byte = s_rx_byte;
    HAL_UART_Receive_IT(&UART_TEST_HANDLE, &s_rx_byte, 1);
}

// 任务里调用：取出并发送
void User_UART_PollEcho(void)
{
    while (s_tail != s_head)
    {
        uint8_t b = s_ring[s_tail];
        s_tail = (s_tail + 1) % UART_RX_RING_SIZE;
        HAL_UART_Transmit(&huart1, &b, 1, 10);
    }
}