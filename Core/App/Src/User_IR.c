#include "User_IR.h"

static uint8_t  s_current_state    = 1;
static uint8_t  s_last_raw         = 1;
static uint32_t s_last_change_tick = 0;

void User_IR_Init(void)
{
    s_last_raw         = HAL_GPIO_ReadPin(TEST_IR_DO_GPIO_Port, TEST_IR_DO_Pin);
    s_current_state    = s_last_raw;
    s_last_change_tick = osKernelGetTickCount();
}

uint8_t User_IR_GetRawLevel(void)
{
    return (HAL_GPIO_ReadPin(TEST_IR_DO_GPIO_Port, TEST_IR_DO_Pin) == GPIO_PIN_SET) ? 1 : 0;
}

/* 无阻塞时间戳消抖：电平变化后，必须稳定 10ms 才被确认 */
uint8_t User_IR_GetDebouncedLevel(void)
{
    uint8_t  raw = User_IR_GetRawLevel();
    uint32_t now = osKernelGetTickCount();

    if (raw != s_last_raw)
    {
        s_last_raw         = raw;
        s_last_change_tick = now;
    }
    else if ((now - s_last_change_tick) >= 10)
    {
        s_current_state = raw;
    }
    return s_current_state;
}