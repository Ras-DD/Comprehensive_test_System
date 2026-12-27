/**
 * @file    App_Diag.h
 * @brief   系统级故障指示与运行时勾子（体积/健壮性优化 D2、D3）
 *
 * 设计目标：板上跑飞或内存不够时，**要能看出来**，而不是静静地卡死。
 * 所有故障都通过 PC13 板载 LED 的闪烁次数区分：
 *
 *   闪 1 次 → 任务 / 队列创建失败（configTOTAL_HEAP_SIZE 不够）
 *   闪 2 次 → 任务栈溢出（configCHECK_FOR_STACK_OVERFLOW）
 *   闪 3 次 → 堆分配失败（configUSE_MALLOC_FAILED_HOOK）
 *
 * 注意：闪灯用的是纯忙等（__NOP 循环），不依赖 SysTick / FreeRTOS 调度，
 *       所以即使内核已经跑飞、中断已经关掉，依然能闪。
 */
#ifndef APP_DIAG_H
#define APP_DIAG_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 故障码 */
#define APP_FAULT_OBJ_CREATE   1u  /* 任务/队列创建失败 */
#define APP_FAULT_STACK_OVF    2u  /* 任务栈溢出 */
#define APP_FAULT_MALLOC_FAIL  3u  /* 堆分配失败 */

/**
 * @brief  故障停机：关中断后用 PC13 反复闪 "code" 次，永不返回
 * @param  code 闪烁次数（用上面的 APP_FAULT_xxx 宏）
 */
void App_FatalBlink(uint8_t code) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* APP_DIAG_H */
