#ifndef COMPREHENSIVE_TEST_SYSTEM_USER_IR_H
#define COMPREHENSIVE_TEST_SYSTEM_USER_IR_H

#include "main.h"

void    User_IR_Init(void);
uint8_t User_IR_GetRawLevel(void);        /* 获取物理电平 0/1 */
uint8_t User_IR_GetDebouncedLevel(void);  /* 获取消抖后的电平 0/1 */

#endif //COMPREHENSIVE_TEST_SYSTEM_USER_IR_H
