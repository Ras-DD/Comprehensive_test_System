#ifndef COMPREHENSIVE_TEST_SYSTEM_SOFTI2C_OLED_H
#define COMPREHENSIVE_TEST_SYSTEM_SOFTI2C_OLED_H
#include "main.h"
#include "User_OLED.h"          /* 复用 OLED_ColorMode / Font / Image 定义 */
#include "font.h"
/* ============================================================
 * 驱动族 & 型号
 * ============================================================ */
typedef enum
{
    OLED_DRV_SSD1306,
    OLED_DRV_SH1106,
} OLED_DriverFamily;

typedef enum
{
    OLED_MODEL_SSD1306_128x64 = 0,
    OLED_MODEL_SSD1306_128x32,
    OLED_MODEL_SSD1306_64x48,
    OLED_MODEL_SH1106_128x64,
    OLED_MODEL_SSD1309_128x64,
    OLED_MODEL_COUNT,
} OLED_Model;

/* 型号参数（由应用层表驱动） */
typedef struct
{
    uint8_t w, h, pages, col_offset;
    uint8_t mux;
    uint8_t com_pins;
    uint8_t seg_remap;
    uint8_t com_scan;
    OLED_DriverFamily family;
} OLED_ModelCfg;

/* ============================================================
 * 底层总线接口（运行时切换的关键）
 *
 * init：底层私有初始化。I2C 做地址探测；SPI 做 RES 复位。
 *       返回 0=成功，非 0=失败
 * write_cmd：发一条命令
 * write_data：发一段数据
 * ============================================================ */
typedef struct
{
    const char *name;
    uint8_t (*init)(const OLED_ModelCfg *cfg, uint8_t i2c_addr);
    void    (*write_cmd)(uint8_t cmd);
    void    (*write_data)(const uint8_t *buf, uint8_t len);
} OLED_Bus;

extern const OLED_Bus OLED_Bus_I2C;
extern const OLED_Bus OLED_Bus_SPI;

/* ============================================================
 * 应用层 API（I2C/SPI 通用）
 * ============================================================ */

/* 初始化。bus 传 &OLED_Bus_I2C 或 &OLED_Bus_SPI
 * i2c_addr 只在 I2C 有效（通常 0x78 或 0x7A），SPI 传 0 */
uint8_t SoftOLED_Init(const OLED_Bus *bus, OLED_Model model, uint8_t i2c_addr);

uint8_t SoftOLED_GetWidth(void);
uint8_t SoftOLED_GetHeight(void);

void SoftOLED_NewFrame(void);
void SoftOLED_ShowFrame(void);
void SoftOLED_SetPixel(uint8_t x, uint8_t y, OLED_ColorMode color);

void SoftOLED_DrawCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color);
void SoftOLED_DrawImage(uint8_t x, uint8_t y, const Image *img, OLED_ColorMode color);

void SoftOLED_PrintASCIIString(uint8_t x, uint8_t y, char *str,
                               const ASCIIFont *font, OLED_ColorMode color);
void SoftOLED_PrintString(uint8_t x, uint8_t y, char *str,
                          const Font *font, OLED_ColorMode color);

/* 测试：每次调用切换一个图案（图/圆/字） */
void SoftOLED_Test(void);


#endif //COMPREHENSIVE_TEST_SYSTEM_SOFTI2C_OLED_H
