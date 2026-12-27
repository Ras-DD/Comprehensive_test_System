/**
 * @file    App_Diag.c
 * @brief   系统级故障指示与运行时勾子（体积/健壮性优化 D2、D3）
 */
#include "FreeRTOS.h"
#include "task.h"

#include "App_Diag.h"
#include "User_LED.h"

/* ---------------------------------------------------------------- 内部工具 */

/**
 * @brief  不依赖 SysTick 的粗延时（故障态下调度器可能已经不可用）
 * @note   72MHz 下 12000 圈约 1ms，只求"看得见"，不求精确
 */
static void app_delay_ms(uint32_t ms)
{
    while (ms-- != 0u)
    {
        volatile uint32_t n = 12000u;
        while (n-- != 0u)
        {
            __NOP();
        }
    }
}

/* ---------------------------------------------------------------- 对外接口 */

void App_FatalBlink(uint8_t code)
{
    /* 故障后不要再被中断/调度打断，专心闪灯 */
    taskDISABLE_INTERRUPTS();

    if (code == 0u)
    {
        code = 1u;
    }

    /* 先长亮 400ms，表示"我已经进入故障态了" */
    User_LED_ON();
    app_delay_ms(400u);

    for (;;)
    {
        for (uint8_t i = 0u; i < code; i++)
        {
            User_LED_OFF();
            app_delay_ms(150u);
            User_LED_ON();
            app_delay_ms(200u);
        }

        /* 组间长灭，方便数清是几闪 */
        User_LED_OFF();
        app_delay_ms(900u);
    }
}

/* ------------------------------------------------------- FreeRTOS 运行时勾子 */
/*
 * 这两个函数在 cmsis_os2.c:2406-2475 里是 __WEAK 的空实现，
 * 这里给出同名强符号即可接管（CubeMX 重新生成代码也不会覆盖本文件）。
 * 真正生效需要 FreeRTOSConfig.h 里打开：
 *   #define configCHECK_FOR_STACK_OVERFLOW 2
 *   #define configUSE_MALLOC_FAILED_HOOK   1
 */

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;

    App_FatalBlink(APP_FAULT_STACK_OVF);
}

void vApplicationMallocFailedHook(void)
{
    App_FatalBlink(APP_FAULT_MALLOC_FAIL);
}
