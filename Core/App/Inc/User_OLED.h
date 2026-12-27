//
// Created by deng12345 on 2026/10/11.
//

#ifndef COMPREHENSIVE_TEST_SYSTEM_OLED_H
#define COMPREHENSIVE_TEST_SYSTEM_OLED_H


#include "font.h"
#include "main.h"
#include "string.h"

typedef enum {
    OLED_COLOR_NORMAL = 0, // 正常模式 黑底白字
    OLED_COLOR_REVERSED    // 反色模式 白底黑字
  } OLED_ColorMode;

/* 显存：8 页 × 128 列，定义在 User_OLED.c。
 * 软件 OLED 页（Soft_OLED.c）复用同一块显存，避免再占 1024 B RAM：
 * 两者都是 128×64 单色、同样的页-列布局，而且从不同时使用。 */
extern uint8_t OLED_GRAM[8][128];

void OLED_Init();
void OLED_DisPlay_On();
void OLED_DisPlay_Off();

/**
 * @brief I2C 总线自救：给从机补 9 个 SCL 时钟 + STOP，然后重新初始化 I2C1
 * @note  屏被拔掉/掉电后 SDA 可能被一直拉低，主机所有传输都会失败；
 *        本函数负责把总线救回来（见 User_OLED.c 的 D1 说明）。
 */
void OLED_I2C_BusRecover(void);

/**
 * @brief 查询屏幕当前是否被判为离线（1 = 离线，正在等下一次自救）
 */
uint8_t OLED_IsOffline(void);

void OLED_NewFrame();
void OLED_ShowFrame();
void OLED_SetPixel(uint8_t x, uint8_t y, OLED_ColorMode color);

void OLED_DrawLine(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, OLED_ColorMode color);
void OLED_DrawRectangle(uint8_t x, uint8_t y, uint8_t w, uint8_t h, OLED_ColorMode color);
void OLED_DrawFilledRectangle(uint8_t x, uint8_t y, uint8_t w, uint8_t h, OLED_ColorMode color);
void OLED_DrawTriangle(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, uint8_t x3, uint8_t y3, OLED_ColorMode color);
void OLED_DrawFilledTriangle(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, uint8_t x3, uint8_t y3, OLED_ColorMode color);
void OLED_DrawCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color);
void OLED_DrawFilledCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color);
void OLED_DrawEllipse(uint8_t x, uint8_t y, uint8_t a, uint8_t b, OLED_ColorMode color);
void OLED_DrawImage(uint8_t x, uint8_t y, const Image *img, OLED_ColorMode color);

void OLED_PrintASCIIChar(uint8_t x, uint8_t y, char ch, const ASCIIFont *font, OLED_ColorMode color);
void OLED_PrintASCIIString(uint8_t x, uint8_t y, char *str, const ASCIIFont *font, OLED_ColorMode color);
void OLED_PrintString(uint8_t x, uint8_t y, char *str, const Font *font, OLED_ColorMode color);

void OLED_Test();
#endif //COMPREHENSIVE_TEST_SYSTEM_OLED_H
