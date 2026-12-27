#ifndef COMPREHENSIVE_TEST_SYSTEM_USER_UART_H
#define COMPREHENSIVE_TEST_SYSTEM_USER_UART_H

#include "main.h"

/* ============================================================
 * 硬件参数集中在这里
 *   换串口：改 UART_TEST_HANDLE
 *   换默认波特率：改 UART_TEST_BAUD_DEF
 * 引脚复用是 CubeMX 在 MspInit 里配的，应用层不碰
 * ============================================================ */
#define UART_TEST_HANDLE        huart1
#define UART_TEST_BAUD_DEF      115200
#define UART_TEST_BAUD_MIN      1200
#define UART_TEST_BAUD_MAX      921600

/* ---------- 初始化 / 参数 ---------- */
void     User_UART_Init(void);
uint8_t  User_UART_SetBaudrate(uint32_t baud);   /* 0=成功，1=失败 */
uint32_t User_UART_GetBaudrate(void);

/* ---------- 发送 ---------- */
void     User_UART_SendByte(uint8_t b);
void     User_UART_SendString(const char *s);

/* ---------- 接收统计 ---------- */
uint16_t User_UART_GetRxCount(void);
uint8_t  User_UART_GetLastByte(void);
void     User_UART_ClearRxCount(void);

/* ---------- 回显 ---------- */
void     User_UART_SetEcho(uint8_t on);
uint8_t  User_UART_GetEcho(void);

void User_UART_PollEcho(void);

#endif //COMPREHENSIVE_TEST_SYSTEM_USER_UART_H
