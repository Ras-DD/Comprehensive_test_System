/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "cmsis_os2.h"
#include "User_Key.h"
#include "User_LED.h"
#include "font.h"
#include "User_OLED.h"
#include "User_PWM.h"
#include "Menu.h"
#include <stdio.h>
#include <stdbool.h>

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */
extern osMessageQueueId_t KeyQueueHandle;
/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define User_LED_Pin GPIO_PIN_13
#define User_LED_GPIO_Port GPIOC
#define MOTOR_AIN1_Pin GPIO_PIN_14
#define MOTOR_AIN1_GPIO_Port GPIOC
#define MOTOR_AIN2_Pin GPIO_PIN_15
#define MOTOR_AIN2_GPIO_Port GPIOC
#define MOTOR_PWMA_Pin GPIO_PIN_0
#define MOTOR_PWMA_GPIO_Port GPIOA
#define MOTOR_PWMB_Pin GPIO_PIN_1
#define MOTOR_PWMB_GPIO_Port GPIOA
#define TEST_PWM1_Pin GPIO_PIN_2
#define TEST_PWM1_GPIO_Port GPIOA
#define TEST_PWM2_Pin GPIO_PIN_3
#define TEST_PWM2_GPIO_Port GPIOA
#define TEST_SPI_CS_Pin GPIO_PIN_4
#define TEST_SPI_CS_GPIO_Port GPIOA
#define TEST_SPI_SCK_Pin GPIO_PIN_5
#define TEST_SPI_SCK_GPIO_Port GPIOA
#define MOTOR_BIN1_Pin GPIO_PIN_6
#define MOTOR_BIN1_GPIO_Port GPIOA
#define TEST_SPI_MOSI_Pin GPIO_PIN_7
#define TEST_SPI_MOSI_GPIO_Port GPIOA
#define TEST_SPI_DC_Pin GPIO_PIN_0
#define TEST_SPI_DC_GPIO_Port GPIOB
#define TEST_SPI_RES_Pin GPIO_PIN_1
#define TEST_SPI_RES_GPIO_Port GPIOB
#define KEY1_Pin GPIO_PIN_10
#define KEY1_GPIO_Port GPIOB
#define KEY2_Pin GPIO_PIN_11
#define KEY2_GPIO_Port GPIOB
#define MOTOR_BIN2_Pin GPIO_PIN_12
#define MOTOR_BIN2_GPIO_Port GPIOB
#define TEST_IR_DO_Pin GPIO_PIN_13
#define TEST_IR_DO_GPIO_Port GPIOB
#define TEST_ECHO_Pin GPIO_PIN_14
#define TEST_ECHO_GPIO_Port GPIOB
#define STEP_EN_Pin GPIO_PIN_15
#define STEP_EN_GPIO_Port GPIOB
#define SERVO_PWM_Pin GPIO_PIN_8
#define SERVO_PWM_GPIO_Port GPIOA
#define TEST_UART_TX_Pin GPIO_PIN_9
#define TEST_UART_TX_GPIO_Port GPIOA
#define TEST_UART_RX_Pin GPIO_PIN_10
#define TEST_UART_RX_GPIO_Port GPIOA
#define STEP_PUL_Pin GPIO_PIN_11
#define STEP_PUL_GPIO_Port GPIOA
#define STEP_DIR_Pin GPIO_PIN_12
#define STEP_DIR_GPIO_Port GPIOA
#define TEST_I2C_SCL_Pin GPIO_PIN_15
#define TEST_I2C_SCL_GPIO_Port GPIOA
#define TEST_I2C_SDA_Pin GPIO_PIN_3
#define TEST_I2C_SDA_GPIO_Port GPIOB
#define ENC_A_Pin GPIO_PIN_4
#define ENC_A_GPIO_Port GPIOB
#define ENC_B_Pin GPIO_PIN_5
#define ENC_B_GPIO_Port GPIOB
#define TEST_TRIG_Pin GPIO_PIN_7
#define TEST_TRIG_GPIO_Port GPIOB
#define OLED_SYS_SCL_Pin GPIO_PIN_8
#define OLED_SYS_SCL_GPIO_Port GPIOB
#define OLED_SYS_SDA_Pin GPIO_PIN_9
#define OLED_SYS_SDA_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
