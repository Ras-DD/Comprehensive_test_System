#include "User_LED.h"

void User_LED_ON(void)
{
    HAL_GPIO_WritePin(User_LED_GPIO_Port, User_LED_Pin, GPIO_PIN_RESET);
}
void User_LED_OFF(void)
{
    HAL_GPIO_WritePin(User_LED_GPIO_Port, User_LED_Pin, GPIO_PIN_SET);
}

void User_LED_Toggle(void)
{
    HAL_GPIO_TogglePin(User_LED_GPIO_Port, User_LED_Pin);
}

/* 优化（B4）：删掉了空转的 StartUserLEDTask —— CubeMX 里并没有创建
 * UserLEDTask，这个函数从来没被调用，编译时还会报一处
 * "unused variable 'Key_get'" 警告。 */
