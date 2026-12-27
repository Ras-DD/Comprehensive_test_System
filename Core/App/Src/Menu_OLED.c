#include "Menu_OLED.h"
#include "Soft_OLED.h"
#include "cmsis_os2.h"
#include <stdio.h>

/* ============================================================
 * 型号选择列表（两个页面共用）
 * ============================================================ */
static const OLED_Model s_model_seq[] =
{
    OLED_MODEL_SSD1306_128x64,
    OLED_MODEL_SSD1306_128x32,
    OLED_MODEL_SSD1306_64x48,
    OLED_MODEL_SH1106_128x64,
    OLED_MODEL_SSD1309_128x64,
};
static const char *s_model_names[] =
{
    "SSD1306 128x64",
    "SSD1306 128x32",
    "SSD1306 64x48",
    "SH1106 128x64",
    "SSD1309 128x64",
};
#define MODEL_COUNT  (sizeof(s_model_seq) / sizeof(s_model_seq[0]))

/* ============================================================
 * I2C 测试页
 * ============================================================ */
static uint8_t s_i2c_model_idx = 0;
static uint8_t s_i2c_status    = 0;   /* 0=待初始化 1=已连接 2=无响应 */

static void i2c_test_render(void)
{
    OLED_PrintString(0, 0, (char *)s_model_names[s_i2c_model_idx],
                     &font16x16, OLED_COLOR_NORMAL);

    const char *st = (s_i2c_status == 2) ? "无响应"
                   : (s_i2c_status == 1) ? "已连接"
                                         : "待初始化";
    OLED_PrintString(0, 16, (char *)st, &font16x16, OLED_COLOR_NORMAL);

    OLED_PrintString(0, 32, "K1测试",     &font16x16, OLED_COLOR_REVERSED);
    OLED_PrintString(0, 48, "编码器选型K2返回",
                     &font16x16, OLED_COLOR_NORMAL);
}

static void i2c_test_on_key(Key_type key)
{
    if (key == Key_ENC_PLUS)
    {
        s_i2c_model_idx = (s_i2c_model_idx + 1) % MODEL_COUNT;
        s_i2c_status = 0;
    }
    else if (key == Key_ENC_MINUS)
    {
        s_i2c_model_idx = (s_i2c_model_idx + MODEL_COUNT - 1) % MODEL_COUNT;
        s_i2c_status = 0;
    }
    else if (key == Key1)
    {
        if (s_i2c_status == 0)
            s_i2c_status = SoftOLED_Init(&OLED_Bus_I2C,
                                         s_model_seq[s_i2c_model_idx], 0x78)
                           ? 2 : 1;

        if (s_i2c_status == 1)
            SoftOLED_Test();
    }
}

static const FuncPage i2c_test_page =
{
    .title      = "I2C屏幕测试",
    .render     = i2c_test_render,
    .on_key     = i2c_test_on_key,
    .on_back    = NULL,
    .refresh_ms = 200,
};

/* ============================================================
 * SPI 测试页
 * ============================================================ */
static uint8_t s_spi_model_idx = 0;
static uint8_t s_spi_status    = 0;   /* 0=待初始化 1=已初始化 2=失败 */

static void spi_test_render(void)
{
    OLED_PrintString(0, 0, (char *)s_model_names[s_spi_model_idx],
                     &font16x16, OLED_COLOR_NORMAL);

    const char *st = (s_spi_status == 2) ? "初始化失败"
                   : (s_spi_status == 1) ? "已初始化"
                                         : "待初始化";
    OLED_PrintString(0, 16, (char *)st, &font16x16, OLED_COLOR_NORMAL);

    OLED_PrintString(0, 32, "K1测试",     &font16x16, OLED_COLOR_REVERSED);
    OLED_PrintString(0, 48, "编码器选型 K2返回",
                     &font16x16, OLED_COLOR_NORMAL);
}

static void spi_test_on_key(Key_type key)
{
    if (key == Key_ENC_PLUS)
    {
        s_spi_model_idx = (s_spi_model_idx + 1) % MODEL_COUNT;
        s_spi_status = 0;
    }
    else if (key == Key_ENC_MINUS)
    {
        s_spi_model_idx = (s_spi_model_idx + MODEL_COUNT - 1) % MODEL_COUNT;
        s_spi_status = 0;
    }
    else if (key == Key1)
    {
        if (s_spi_status == 0)
            s_spi_status = SoftOLED_Init(&OLED_Bus_SPI,
                                         s_model_seq[s_spi_model_idx], 0)
                           ? 2 : 1;

        if (s_spi_status == 1)
            SoftOLED_Test();
    }
}

static const FuncPage spi_test_page =
{
    .title      = "SPI屏幕测试",
    .render     = spi_test_render,
    .on_key     = spi_test_on_key,
    .on_back    = NULL,
    .refresh_ms = 200,
};

/* ============================================================
 * OLED 信息页
 * ============================================================ */
static void oled_info_render(void)
{
    char line[24];
    uint32_t sec = osKernelGetTickCount() / 1000;

    OLED_PrintString(0, 0, "OLED 状态", &font16x16, OLED_COLOR_NORMAL);
    OLED_PrintString(0, 16, "工作正常",  &font16x16, OLED_COLOR_NORMAL);

    snprintf(line, sizeof(line), "运行:%lus", (unsigned long)sec);
    OLED_PrintString(0, 32, line, &font16x16, OLED_COLOR_NORMAL);

    OLED_PrintString(0, 48, "K2:返回", &font16x16, OLED_COLOR_NORMAL);
}

static const FuncPage oled_info_page =
{
    .title      = "OLED信息",
    .render     = oled_info_render,
    .on_key     = NULL,
    .on_back    = NULL,
    .refresh_ms = 500,
};

/* ============================================================
 * OLED 二级菜单
 * ============================================================ */
const MenuItem OLED_L2_items[] =
{
    { .text = "OLED 信息",   .page = &oled_info_page },
    { .text = "I2C屏幕测试", .page = &i2c_test_page  },
    { .text = "SPI屏幕测试", .page = &spi_test_page  },
};

_Static_assert(sizeof(OLED_L2_items) / sizeof(OLED_L2_items[0]) == OLED_L2_ITEM_COUNT,
               "OLED_L2_ITEM_COUNT 与实际数组大小不一致");