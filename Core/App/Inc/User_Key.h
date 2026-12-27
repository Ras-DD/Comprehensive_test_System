//
// Created by deng12345 on 2026/10/9.
//

#ifndef COMPREHENSIVE_TEST_SYSTEM_KEY_H
#define COMPREHENSIVE_TEST_SYSTEM_KEY_H

#include "cmsis_os2.h"

#include <stdint.h>

typedef enum
{
    KeyNone = 0,
    Key1 = 1,
    Key2 = 2,
    Key_ENC_PLUS = 3,
    Key_ENC_MINUS = 4,
} Key_type;

#include "main.h"//防止重复包含

extern Key_type User_Key;
extern void StartKeyTask(void *argument);

#endif //COMPREHENSIVE_TEST_SYSTEM_KEY_H
