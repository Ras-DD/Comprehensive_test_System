#include "User_PWM.h"

#define STEP_DIR_HIGH()  HAL_GPIO_WritePin(STEP_DIR_GPIO_Port, STEP_DIR_Pin, GPIO_PIN_SET)
#define STEP_DIR_LOW()   HAL_GPIO_WritePin(STEP_DIR_GPIO_Port, STEP_DIR_Pin, GPIO_PIN_RESET)
#define STEP_EN_HIGH()   HAL_GPIO_WritePin(STEP_EN_GPIO_Port, STEP_EN_Pin, GPIO_PIN_SET)
#define STEP_EN_LOW()    HAL_GPIO_WritePin(STEP_EN_GPIO_Port, STEP_EN_Pin, GPIO_PIN_RESET)


/* 电机和测试PWM部分 */
void User_PWM_Motor_DeInit(void)//重新初始化PWM
{
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_2);
    HAL_TIM_PWM_DeInit(&htim2);
    MX_TIM2_Init();
}

void User_PWM_Motor_SetPrescaler(uint16_t Prescaler)//设置分频系数
{
    __HAL_TIM_SET_PRESCALER(&htim2, Prescaler);
}

void User_PWM_Motor_SetAutoReload(uint16_t Period)//设置自动重载值
{
    __HAL_TIM_SET_AUTORELOAD(&htim2, Period);
}

uint32_t User_PWM_MotorAndParamPWM_GetAutoReload(void)//获取自动重载值
{
    return __HAL_TIM_GET_AUTORELOAD(&htim2);
}

void User_PWM_Motor_Start(void)//启动PWM
{
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2);
}

void User_PWM_Motor_Stop(void)//停止PWM
{
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_2);
}

void User_PWM_Motor_SetDuty(uint32_t Left,uint32_t Right)//设置PWM占空比
{
    //占空比=(占空比/100)*自动重装载值+1
    uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim2);

    /* 优化：Left/Right 是无符号数，"< 0" 判断恒假，删掉；
     *       上界改成 arr + 1 —— CCR > ARR 时硬件输出恒高，正好对应 100%。 */
    if (Left > arr + 1u)
        Left = arr + 1u;
    if (Right > arr + 1u)
        Right = arr + 1u;

    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, Left);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, Right);
}

void User_PWM_ParamPWM_DeInit(void)
{
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_3);
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_4);
    HAL_TIM_PWM_DeInit(&htim2);
    MX_TIM2_Init();
}

void User_PWM_ParamPWM_Start(void)//启动测试PWM
{
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_3);
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_4);
}

void User_PWM_ParamPWM_Stop(void)
{
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_3);
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_4);
}

void User_PWM_ParamPWM_SetDuty(uint32_t Left,uint32_t Right)
{
    uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim2);
    /* 同 Motor 通道：去掉恒假的 "< 0" 判断，上界用 arr+1 表示 100% */
    if (Left > arr + 1u)
        Left = arr + 1u;
    if (Right > arr + 1u)
        Right = arr + 1u;

    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, Left);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_4, Right);
}

/* 舵机部分 */
void User_PWM_Servo_DeInit(void)//重新初始化舵机的PWM
{
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);
    HAL_TIM_PWM_DeInit(&htim1);
    MX_TIM1_Init();
}

void User_PWM_Servo_Start(void)//启动舵机的PWM
{
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
}

void User_PWM_Servo_Stop(void)//停止舵机的PWM
{
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);
}

void User_PWM_Servo_SetDuty(uint32_t Value)//设置舵机的PWM占空比
{//Value
    //一般舵机的频率为50Hz，占空比为2.5%到12.5%
    //占空比=(占空比/100)*自动重装载值+1
    uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim1);
    uint32_t period = arr + 1;   // 实际周期计数（<= 65536）
    /* B3：period*125 最大 8.2e6，32 位足够，不必用 64 位乘法 */
    uint32_t min = (period * 25u) / 1000u;
    uint32_t max = (period * 125u) / 1000u;
    if (Value > max)
        Value = max;
    else if (Value < min)
        Value = min;
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, Value);
}

void User_PWM_StepMotor_SetFreq(uint32_t hz)
{
    if (hz == 0)
        hz = 1;
    __HAL_TIM_SET_PRESCALER(&htim1, 71);                 /* 1MHz */
    uint32_t arr = STEPMOTOR_TIM_CNT_CLK / hz - 1;
    if (arr > 65535)
        arr = 65535;
    __HAL_TIM_SET_AUTORELOAD(&htim1, arr);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, (arr + 1) / 2);
}

void User_PWM_StepMotor_Start(void)
{
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);
}

void User_PWM_StepMotor_Stop(void)
{
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_4);
}

void User_PWM_StepMotor_SetDir(uint8_t dir)
{
    if (dir)
        STEP_DIR_HIGH();
    else
        STEP_DIR_LOW();
}

void User_PWM_StepMotor_Enable(uint8_t en)
{
    if (en)
        STEP_EN_HIGH();
    else
        STEP_EN_LOW();
}

void User_PWM_Servo_Config(void)
{
    __HAL_TIM_SET_PRESCALER(&htim1, 71);
    __HAL_TIM_SET_AUTORELOAD(&htim1, 19999);            /* 50Hz */
}

void User_PWM_Motor_SetDirection(uint8_t dir)
{
    if (dir == 1) // 正转
    {
        // Motor_AIN1 = 1; Motor_AIN2 = 0;
        HAL_GPIO_WritePin(MOTOR_AIN1_GPIO_Port, MOTOR_AIN1_Pin, GPIO_PIN_SET);
        HAL_GPIO_WritePin(MOTOR_AIN2_GPIO_Port, MOTOR_AIN2_Pin, GPIO_PIN_RESET);
    }
    else if (dir == 2) // 反转
    {
        // Motor_AIN1 = 0; Motor_AIN2 = 1;
        HAL_GPIO_WritePin(MOTOR_AIN1_GPIO_Port, MOTOR_AIN1_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_AIN2_GPIO_Port, MOTOR_AIN2_Pin, GPIO_PIN_SET);
    }
    else // 停止 (0)
    {
        // Motor_AIN1 = 0; Motor_AIN2 = 0;
        HAL_GPIO_WritePin(MOTOR_AIN1_GPIO_Port, MOTOR_AIN1_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_AIN2_GPIO_Port, MOTOR_AIN2_Pin, GPIO_PIN_RESET);
    }
}

void User_PWM_ParamPWM_SetDirection(uint8_t dir)
{
    if (dir == 1) // 正转
    {
        // Motor_BIN1 = 1; Motor_BIN2 = 0;
        HAL_GPIO_WritePin(MOTOR_BIN1_GPIO_Port, MOTOR_BIN1_Pin, GPIO_PIN_SET);
        HAL_GPIO_WritePin(MOTOR_BIN2_GPIO_Port, MOTOR_BIN2_Pin, GPIO_PIN_RESET);
    }
    else if (dir == 2) // 反转
    {
        // Motor_BIN1 = 0; Motor_BIN2 = 1;
        HAL_GPIO_WritePin(MOTOR_BIN1_GPIO_Port, MOTOR_BIN1_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_BIN2_GPIO_Port, MOTOR_BIN2_Pin, GPIO_PIN_SET);
    }
    else // 停止 (0)
    {
        // Motor_BIN1 = 0; Motor_BIN2 = 0;
        HAL_GPIO_WritePin(MOTOR_BIN1_GPIO_Port, MOTOR_BIN1_Pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_BIN2_GPIO_Port, MOTOR_BIN2_Pin, GPIO_PIN_RESET);
    }
}
