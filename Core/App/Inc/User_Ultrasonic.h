#ifndef COMPREHENSIVE_TEST_SYSTEM_USER_ULTRASONIC_H
#define COMPREHENSIVE_TEST_SYSTEM_USER_ULTRASONIC_H

#include "main.h"

/* MeasureCm10 返回码 */
#define ULTRA_OK            0   /* 成功，*cm10 有效 */
#define ULTRA_ERR_TIMEOUT   1   /* 有上升沿，但等不到下降沿 */
#define ULTRA_ERR_NOECHO    2   /* 等不到上升沿（模块没接/没上电/遮挡太远） */
#define ULTRA_ERR_INVALID   3   /* 脉宽换算出的距离超出 2~600cm */
#define ULTRA_ERR_OUT_OF_RANGE  4   /* 超出 600cm（返回 66ms 脉宽） */
#define ULTRA_ERR_BUSY      5   /* 距上次测量不足 80ms 且不允许等待（本次跳过） */

void    User_Ultrasonic_Init(void);

/**
 * @brief  测距，结果以 0.1cm 为单位的整数返回（体积优化 B2）
 * @param  cm10       输出，单位 0.1cm（例如 123 表示 12.3cm）
 * @param  allow_wait 1 = 不足 80ms 间隔时用 osDelay 等一下（单次测量用）
 *                    0 = 不等，直接返回 ULTRA_ERR_BUSY（连续测量用，避免阻塞 UI）
 * @return ULTRA_OK 或 ULTRA_ERR_xxx
 * @note   内部全程整数运算，不再链接任何软件浮点库（省 2.6KB Flash）。
 */
uint8_t User_Ultrasonic_MeasureCm10(uint16_t *cm10, uint8_t allow_wait);

#endif //COMPREHENSIVE_TEST_SYSTEM_USER_ULTRASONIC_H
