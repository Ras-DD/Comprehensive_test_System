#include "Soft_OLED_SPI.h"

/* ============================================================
 * 硬件 SPI1 + 软件 CS/DC/RES
 *
 * 前提：
 *   - CubeMX 里 SPI1 已配置为 Master, 8bit, Mode0, 9MHz
 *   - TEST_SPI_CS/DC/RES 都配置为 GPIO_Output Push-Pull
 *   - TEST_SPI_SCK/MOSI 由 SPI1 复用功能接管
 * ============================================================ */
extern SPI_HandleTypeDef hspi1;

#define SPI_CS_LOW()   HAL_GPIO_WritePin(TEST_SPI_CS_GPIO_Port,  TEST_SPI_CS_Pin,  GPIO_PIN_RESET)
#define SPI_CS_HIGH()  HAL_GPIO_WritePin(TEST_SPI_CS_GPIO_Port,  TEST_SPI_CS_Pin,  GPIO_PIN_SET)
#define SPI_DC_CMD()   HAL_GPIO_WritePin(TEST_SPI_DC_GPIO_Port,  TEST_SPI_DC_Pin,  GPIO_PIN_RESET)
#define SPI_DC_DATA()  HAL_GPIO_WritePin(TEST_SPI_DC_GPIO_Port,  TEST_SPI_DC_Pin,  GPIO_PIN_SET)
#define SPI_RES_LOW()  HAL_GPIO_WritePin(TEST_SPI_RES_GPIO_Port, TEST_SPI_RES_Pin, GPIO_PIN_RESET)
#define SPI_RES_HIGH() HAL_GPIO_WritePin(TEST_SPI_RES_GPIO_Port, TEST_SPI_RES_Pin, GPIO_PIN_SET)

/* ============================================================
 * 底层接口实现
 * ============================================================ */
static uint8_t SPI_Init(const OLED_ModelCfg *cfg, uint8_t addr)
{
    (void)cfg;
    (void)addr;

    /* 4 线 SPI 硬件复位：按 SSD1306 手册要求 3us 以上，稳妥用 20ms */
    SPI_CS_HIGH();
    SPI_DC_DATA();                /* 空闲时 DC 拉高，避免误判 */

    SPI_RES_HIGH();
    HAL_Delay(10);
    SPI_RES_LOW();
    HAL_Delay(20);
    SPI_RES_HIGH();
    HAL_Delay(20);

    /* 部分模块需要复位后再等待上电稳定 */
    HAL_Delay(50);

    return 0;                     /* SPI 没有 ACK，初始化即成功 */
}

/* D1：SPI 也不能用 HAL_MAX_DELAY 死等（排线一松就整机卡住），改成 20ms 有界超时；
 *     发送失败就当没发，UI 继续跑。 */
#define SPI_TX_TIMEOUT_MS  20u

static void SPI_WriteCmd(uint8_t cmd)
{
    SPI_DC_CMD();
    SPI_CS_LOW();
    (void)HAL_SPI_Transmit(&hspi1, &cmd, 1, SPI_TX_TIMEOUT_MS);
    SPI_CS_HIGH();
}

static void SPI_WriteData(const uint8_t *buf, uint8_t len)
{
    SPI_DC_DATA();
    SPI_CS_LOW();
    (void)HAL_SPI_Transmit(&hspi1, (uint8_t *)buf, len, SPI_TX_TIMEOUT_MS);
    SPI_CS_HIGH();
}

/* ============================================================
 * 对外总线表
 * ============================================================ */
const OLED_Bus OLED_Bus_SPI =
{
    .name       = "SPI",
    .init       = SPI_Init,
    .write_cmd  = SPI_WriteCmd,
    .write_data = SPI_WriteData,
};