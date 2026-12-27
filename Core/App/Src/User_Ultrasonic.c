#include "User_Ultrasonic.h"
#include "cmsis_os2.h"

/* 引脚操作 */
#define TRIG_HIGH()  HAL_GPIO_WritePin(TEST_TRIG_GPIO_Port, TEST_TRIG_Pin, GPIO_PIN_SET)
#define TRIG_LOW()   HAL_GPIO_WritePin(TEST_TRIG_GPIO_Port, TEST_TRIG_Pin, GPIO_PIN_RESET)
#define ECHO_READ()  (HAL_GPIO_ReadPin(TEST_ECHO_GPIO_Port, TEST_ECHO_Pin) == GPIO_PIN_SET)

/*
 * DWT 周期计数器 → 微秒
 * 72MHz 下 s_div_us = 72，CYCCNT/72 即微秒。
 * CYCCNT 32 位，72MHz 约 59.6 秒回绕，单次测量几百 ms 内完成，
 * 无符号减法 (t2 - t1) 自动处理回绕。
 */
static uint32_t s_div_us    = 72;
static uint32_t s_last_tick = 0;     /* 上次测量完成的 tick，用于 80ms 间隔保护 */

void User_Ultrasonic_Init(void)
{
    TRIG_LOW();

    /* 使能 DWT 周期计数器（不需要调试器连接也能计数） */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    s_div_us = SystemCoreClock / 1000000UL;
    if (s_div_us == 0) s_div_us = 1;

    s_last_tick = 0;
}

/**
 * @note 优化点（B2/D5）：
 *       1. 忙等改成直接比较 CYCCNT 周期数，循环里不再做除法；
 *       2. 全程整数运算，距离以 0.1cm 输出，(pulse_us*10+29)/58 四舍五入，
 *          pulse_us <= 66000 → 660000，32 位不溢出；
 *       3. 去掉未使用的 t_rise，删掉多余的 SystemCoreClock 除法（每次调用一次除法）。
 */
uint8_t User_Ultrasonic_MeasureCm10(uint16_t *cm10, uint8_t allow_wait)
{
    if (cm10 == 0) return ULTRA_ERR_INVALID;

    /* 1. 两次测量间隔 80ms（E4：连续测量模式下不在这里 osDelay，
     *    否则每次渲染都会把 UI 任务卡住 80ms，按键响应变慢） */
    uint32_t now = osKernelGetTickCount();
    if (s_last_tick != 0)
    {
        uint32_t dt = now - s_last_tick;
        if (dt < 80u)
        {
            if (!allow_wait) return ULTRA_ERR_BUSY;
            osDelay(80u - dt);
        }
    }

    uint32_t div = s_div_us;             /* 1µs 对应的 CYCCNT 周期数（72MHz 下为 72） */

    /* 2. 发 12µs 高脉冲（加入 tick 绝对超时，防卡死） */
    TRIG_LOW();
    uint32_t start_tick = osKernelGetTickCount();
    uint32_t t = DWT->CYCCNT;
    while ((DWT->CYCCNT - t) < (2u * div)) {
        if (osKernelGetTickCount() - start_tick > 5) return ULTRA_ERR_TIMEOUT;
    }

    TRIG_HIGH();
    t = DWT->CYCCNT;
    start_tick = osKernelGetTickCount();
    while ((DWT->CYCCNT - t) < (12u * div)) {
        if (osKernelGetTickCount() - start_tick > 5) break;
    }
    TRIG_LOW();

    /* 3. 等上升沿，超时 15ms */
    start_tick = osKernelGetTickCount();
    while (HAL_GPIO_ReadPin(TEST_ECHO_GPIO_Port, TEST_ECHO_Pin) == GPIO_PIN_RESET)
    {
        // 如果 DWT 卡住，这里也最多卡 15ms 就会强制跳出
        if (osKernelGetTickCount() - start_tick > 15) {
            s_last_tick = osKernelGetTickCount();
            return ULTRA_ERR_NOECHO;
        }
    }

    /* 4. 等下降沿，超时 80ms */
    uint32_t t_start = DWT->CYCCNT;
    start_tick = osKernelGetTickCount();
    while (HAL_GPIO_ReadPin(TEST_ECHO_GPIO_Port, TEST_ECHO_Pin) == GPIO_PIN_SET)
    {
        if (osKernelGetTickCount() - start_tick > 80) {
            s_last_tick = osKernelGetTickCount();
            return ULTRA_ERR_TIMEOUT;
        }
    }

    uint32_t t_end = DWT->CYCCNT;

    s_last_tick = osKernelGetTickCount();
    uint32_t pulse_us = (t_end - t_start) / div;   /* 每次测量只做这一次 32 位除法 */

    /* 5. 超量程判断 */
    if (pulse_us > 66000u) return ULTRA_ERR_OUT_OF_RANGE;

    /* 6. 距离换算：d = pulse_us / 58 cm，这里直接算 0.1cm 并四舍五入 */
    uint32_t d10 = ((pulse_us * 10u) + 29u) / 58u;
    if ((d10 < 20u) || (d10 > 6000u)) return ULTRA_ERR_INVALID;   /* 2.0 ~ 600.0 cm */

    *cm10 = (uint16_t)d10;
    return ULTRA_OK;
}