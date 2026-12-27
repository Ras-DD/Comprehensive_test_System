//
// Created by deng12345 on 2026/10/9.
//

#ifndef COMPREHENSIVE_TEST_SYSTEM_USER_PWM_H
#define COMPREHENSIVE_TEST_SYSTEM_USER_PWM_H

#include "main.h"
#include "tim.h"



void User_PWM_Motor_DeInit(void);
void User_PWM_Motor_SetPrescaler(uint16_t Prescaler);
void User_PWM_Motor_SetAutoReload(uint16_t Period);
void User_PWM_Motor_SetDuty(uint32_t Left,uint32_t Right);
void User_PWM_Motor_Start(void);
void User_PWM_Motor_Stop(void);

void User_PWM_ParamPWM_Start(void);
void User_PWM_ParamPWM_Stop(void);
void User_PWM_ParamPWM_SetDuty(uint32_t Left,uint32_t Right);
void User_PWM_ParamPWM_DeInit(void);

uint32_t User_PWM_MotorAndParamPWM_GetAutoReload(void);

void User_PWM_Servo_DeInit(void);
void User_PWM_Servo_Start(void);
void User_PWM_Servo_Stop(void);
void User_PWM_Servo_SetDuty(uint32_t Value);
void User_PWM_Servo_Config(void);/* 舵机：显式恢复 TIM1 为 50Hz 配置（解决 ARR 被步进改过的问题） */

/* 步进电机（TIM1 CH4，与舵机共享 PSC/ARR） */
#define STEPMOTOR_TIM_CNT_CLK   1000000UL/* PSC=71 → 1MHz 计数时钟，按 CubeMX 实际值改 */

void User_PWM_StepMotor_SetFreq(uint32_t hz);
void User_PWM_StepMotor_Start(void);
void User_PWM_StepMotor_Stop(void);
void User_PWM_StepMotor_SetDir(uint8_t dir);
void User_PWM_StepMotor_Enable(uint8_t en);

#endif //COMPREHENSIVE_TEST_SYSTEM_USER_PWM_H
