#include "Soft_OLED_I2C.h"

/* ============================================================
 * 软 I2C 引脚（CubeMX 里必须配置成 GPIO_Output + Open Drain）
 * ============================================================ */
#define SOFT_SCL_HIGH()  HAL_GPIO_WritePin(TEST_I2C_SCL_GPIO_Port, TEST_I2C_SCL_Pin, GPIO_PIN_SET)
#define SOFT_SCL_LOW()   HAL_GPIO_WritePin(TEST_I2C_SCL_GPIO_Port, TEST_I2C_SCL_Pin, GPIO_PIN_RESET)
#define SOFT_SDA_HIGH()  HAL_GPIO_WritePin(TEST_I2C_SDA_GPIO_Port, TEST_I2C_SDA_Pin, GPIO_PIN_SET)
#define SOFT_SDA_LOW()   HAL_GPIO_WritePin(TEST_I2C_SDA_GPIO_Port, TEST_I2C_SDA_Pin, GPIO_PIN_RESET)
#define SOFT_SDA_READ()  HAL_GPIO_ReadPin (TEST_I2C_SDA_GPIO_Port, TEST_I2C_SDA_Pin)

static uint8_t s_addr = 0x78;

static void SoftI2C_Delay(void)
{
    for (volatile uint8_t i = 0; i < 20; i++) __NOP();
}

static void SoftI2C_Start(void)
{
    SOFT_SDA_HIGH();
    SOFT_SCL_HIGH();
    SoftI2C_Delay();
    SOFT_SDA_LOW();
    SoftI2C_Delay();
    SOFT_SCL_LOW();
    SoftI2C_Delay();
}

static void SoftI2C_Stop(void)
{
    SOFT_SDA_LOW();
    SOFT_SCL_HIGH();
    SoftI2C_Delay();
    SOFT_SDA_HIGH();
    SoftI2C_Delay();
}

/* 返回 0=收到 ACK，1=无应答 */
static uint8_t SoftI2C_WriteByte(uint8_t byte)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        SOFT_SCL_LOW();
        if (byte & 0x80) SOFT_SDA_HIGH();
        else             SOFT_SDA_LOW();
        byte <<= 1;
        SoftI2C_Delay();
        SOFT_SCL_HIGH();
        SoftI2C_Delay();
    }
    SOFT_SCL_LOW();
    SOFT_SDA_HIGH();
    SoftI2C_Delay();
    SOFT_SCL_HIGH();
    SoftI2C_Delay();

    uint8_t nack = SOFT_SDA_READ() ? 1 : 0;

    SOFT_SCL_LOW();
    SoftI2C_Delay();
    return nack;
}

/* ============================================================
 * 底层接口实现
 * ============================================================ */
static uint8_t I2C_Init(const OLED_ModelCfg *cfg, uint8_t addr)
{
    (void)cfg;
    s_addr = addr;

    osDelay(20);

    /* 地址探测 */
    SoftI2C_Start();
    uint8_t nack = SoftI2C_WriteByte(s_addr);
    SoftI2C_Stop();

    return nack;
}

static void I2C_WriteCmd(uint8_t cmd)
{
    SoftI2C_Start();
    if (SoftI2C_WriteByte(s_addr)) { SoftI2C_Stop(); return; }
    if (SoftI2C_WriteByte(0x00))   { SoftI2C_Stop(); return; }  /* 控制字节：命令 */
    if (SoftI2C_WriteByte(cmd))    { SoftI2C_Stop(); return; }
    SoftI2C_Stop();
}

static void I2C_WriteData(const uint8_t *buf, uint8_t len)
{
    SoftI2C_Start();
    if (SoftI2C_WriteByte(s_addr)) { SoftI2C_Stop(); return; }
    if (SoftI2C_WriteByte(0x40))   { SoftI2C_Stop(); return; }  /* 控制字节：数据 */

    for (uint8_t i = 0; i < len; i++)
    {
        if (SoftI2C_WriteByte(buf[i])) { SoftI2C_Stop(); return; }
    }
    SoftI2C_Stop();
}

/* ============================================================
 * 对外总线表
 * ============================================================ */
const OLED_Bus OLED_Bus_I2C =
{
    .name       = "I2C",
    .init       = I2C_Init,
    .write_cmd  = I2C_WriteCmd,
    .write_data = I2C_WriteData,
};