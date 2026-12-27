/**
 * @file oled.c
 * @brief 波特律动OLED驱动(SSD1306)
 * @anchor 波特律动(keysking 博哥在学习)
 * @version 1.0
 * @date 2023-08-19
 * @license MIT License
 *
 * @attention
 * 本驱动库针对波特律动·keysking的STM32教程学习套件进行开发
 * 在其他平台或驱动芯片上使用可能需要进行移植
 *
 * @note
 * 使用流程:
 * 1. STM32初始化IIC完成后调用OLED_Init()初始化OLED. 注意STM32启动比OLED上电快, 可等待20ms再初始化OLED
 * 2. 调用OLED_NewFrame()开始绘制新的一帧
 * 3. 调用OLED_DrawXXX()系列函数绘制图形到显存 调用OLED_Printxxx()系列函数绘制文本到显存
 * 4. 调用OLED_ShowFrame()将显存内容显示到OLED
 *
 * @note
 * 为保证中文显示正常 请将编译器的字符集设置为UTF-8
 *
 */
#include "User_OLED.h"
#include "i2c.h"
#include <math.h>
#include <stdlib.h>

// OLED器件地址
#define OLED_ADDRESS 0x78

// OLED参数
#define OLED_PAGE 8            // OLED页数
#define OLED_ROW 8 * OLED_PAGE // OLED行数
#define OLED_COLUMN 128        // OLED列数

// 显存
uint8_t OLED_GRAM[OLED_PAGE][OLED_COLUMN];

// ========================== 底层通信函数 ==========================

/* ------------------------------------------------------------------
 * D1：I2C 有界超时 + 总线自救
 *
 * 原来用 HAL_MAX_DELAY 死等：排线一松 / 屏没上电，菜单任务就永远卡在
 * HAL_I2C_Master_Transmit 里，整机表现为"死机"（按键也不响应）。
 * 现在：
 *   1. 每次传输最多 20ms；
 *   2. 本帧只要有一笔失败，剩余事务全部跳过（不再一笔一笔地等）；
 *   3. 整帧失败把屏幕判为"离线"，离线期间 OLED_ShowFrame() 立即返回，
 *      UI/按键照常响应；最多每 500ms 试一次自救（9 个时钟 + 重新初始化）。
 * ------------------------------------------------------------------ */
#define OLED_I2C_TIMEOUT_MS     20u
#define OLED_RECOVER_PERIOD_MS  500u

static volatile uint8_t s_i2c_fault     = 0;   /* 本帧已有事务失败 */
static uint8_t          s_screen_dead   = 0;   /* 屏幕判为离线 */
static uint8_t          s_in_recover    = 0;   /* 自救流程内部重入保护 */
static uint32_t         s_last_recover  = 0;

/* 底层单次传输，返回 0 表示成功 */
static uint8_t oled_i2c_tx(const uint8_t *data, uint16_t len)
{
  if (s_i2c_fault)
  {
    return 1;   /* 本帧已经失败过，剩下的不再浪费超时时间 */
  }
  if (HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, (uint8_t *)data, len,
                              OLED_I2C_TIMEOUT_MS) != HAL_OK)
  {
    s_i2c_fault = 1;
    return 1;
  }
  return 0;
}

/* 空循环延时，纯 GPIO 打波形用（不依赖 HAL_Delay / tick） */
static void oled_delay_loops(uint32_t n)
{
  while (n-- > 0u)
  {
    __NOP();
  }
}

/**
 * @brief I2C 总线自救：给从机补 9 个时钟 + 一个 STOP，再重新初始化外设
 * @note  屏幕在"读数据"状态被拔线时会一直拉低 SDA，主机此后所有传输都失败。
 *        打 9 个 SCL 时钟可以把从机内部状态机走完、释放 SDA。
 *        用双开漏驱动（高电平靠外部上拉释放），结束后把引脚交还 I2C 外设。
 */
void OLED_I2C_BusRecover(void)
{
  GPIO_InitTypeDef g = {0};

  HAL_I2C_DeInit(&hi2c1);        /* 释放 I2C 外设，引脚变回普通 GPIO */

  g.Pin   = OLED_SYS_SCL_Pin | OLED_SYS_SDA_Pin;
  g.Mode  = GPIO_MODE_OUTPUT_OD;
  g.Pull  = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &g);

  /* 先释放两根线为高电平 */
  HAL_GPIO_WritePin(GPIOB, OLED_SYS_SCL_Pin | OLED_SYS_SDA_Pin, GPIO_PIN_SET);
  oled_delay_loops(2000);

  /* 9 个时钟 */
  for (uint8_t i = 0; i < 9u; i++)
  {
    HAL_GPIO_WritePin(GPIOB, OLED_SYS_SCL_Pin, GPIO_PIN_RESET);
    oled_delay_loops(1000);
    HAL_GPIO_WritePin(GPIOB, OLED_SYS_SCL_Pin, GPIO_PIN_SET);
    oled_delay_loops(1000);
  }

  /* 补一个 STOP：SCL 高电平期间 SDA 由低变高 */
  HAL_GPIO_WritePin(GPIOB, OLED_SYS_SDA_Pin, GPIO_PIN_RESET);
  oled_delay_loops(1000);
  HAL_GPIO_WritePin(GPIOB, OLED_SYS_SCL_Pin, GPIO_PIN_SET);
  oled_delay_loops(1000);
  HAL_GPIO_WritePin(GPIOB, OLED_SYS_SDA_Pin, GPIO_PIN_SET);
  oled_delay_loops(1000);

  MX_I2C1_Init();                /* 引脚重新配回 AF_OD，外设重新上电 */
}

/**
 * @brief 向OLED发送数据的函数
 * @param data 要发送的数据
 * @param len 要发送的数据长度
 * @return None
 * @note 此函数是移植本驱动时的重要函数 将本驱动库移植到其他平台时应根据实际情况修改此函数
 */
void OLED_Send(uint8_t *data, uint8_t len)
{
  (void)oled_i2c_tx(data, len);
}

/**
 * @brief 向OLED发送指令
 */
void OLED_SendCmd(uint8_t cmd)
{
  uint8_t buf[2];
  buf[0] = 0x00;   /* 控制字节：后面是命令 */
  buf[1] = cmd;
  (void)oled_i2c_tx(buf, 2u);
}

// ========================== OLED驱动函数 ==========================

/**
 * @brief 初始化OLED (SSD1306)
 * @note 此函数是移植本驱动时的重要函数 将本驱动库移植到其他驱动芯片时应根据实际情况修改此函数
 */
void OLED_Init()
{
  OLED_SendCmd(0xAE); /*关闭显示 display off*/

  OLED_SendCmd(0x20);
  OLED_SendCmd(0x10);

  OLED_SendCmd(0xB0);

  OLED_SendCmd(0xC8);

  OLED_SendCmd(0x00);
  OLED_SendCmd(0x10);

  OLED_SendCmd(0x40);

  OLED_SendCmd(0x81);

  OLED_SendCmd(0xDF);
  OLED_SendCmd(0xA1);

  OLED_SendCmd(0xA6);
  OLED_SendCmd(0xA8);

  OLED_SendCmd(0x3F);

  OLED_SendCmd(0xA4);

  OLED_SendCmd(0xD3);
  OLED_SendCmd(0x00);

  OLED_SendCmd(0xD5);
  OLED_SendCmd(0xF0);

  OLED_SendCmd(0xD9);
  OLED_SendCmd(0x22);

  OLED_SendCmd(0xDA);
  OLED_SendCmd(0x12);

  OLED_SendCmd(0xDB);
  OLED_SendCmd(0x20);

  OLED_SendCmd(0x8D);
  OLED_SendCmd(0x14);

  OLED_NewFrame();
  OLED_ShowFrame();

  OLED_SendCmd(0xAF); /*开启显示 display ON*/
}

void OLED_Test()
{
  OLED_NewFrame();
  // OLED_DrawCircle(64, 32, 32, OLED_COLOR_NORMAL);
  // for (uint8_t i = 0; i < 64; i++)
  // {
  //   OLED_NewFrame();
  //   OLED_DrawCircle(64, 32, i, OLED_COLOR_NORMAL);
  //   OLED_DrawCircle(64, 32, 2*i, OLED_COLOR_NORMAL);
  //   OLED_DrawCircle(64, 32, 3*i, OLED_COLOR_NORMAL);
  //   OLED_ShowFrame();
  // }
  OLED_DrawImage(32,0,&DC_rasImg,OLED_COLOR_NORMAL);
  OLED_ShowFrame();
}

/**
 * @brief 开启OLED显示
 */
void OLED_DisPlay_On()
{
  OLED_SendCmd(0x8D); // 电荷泵使能
  OLED_SendCmd(0x14); // 开启电荷泵
  OLED_SendCmd(0xAF); // 点亮屏幕
}

/**
 * @brief 关闭OLED显示
 */
void OLED_DisPlay_Off()
{
  OLED_SendCmd(0x8D); // 电荷泵使能
  OLED_SendCmd(0x10); // 关闭电荷泵
  OLED_SendCmd(0xAE); // 关闭屏幕
}

/**
 * @brief 设置颜色模式 黑底白字或白底黑字
 * @param ColorMode 颜色模式COLOR_NORMAL/COLOR_REVERSED
 * @note 此函数直接设置屏幕的颜色模式
 */
void OLED_SetColorMode(OLED_ColorMode mode)
{
  if (mode == OLED_COLOR_NORMAL)
  {
    OLED_SendCmd(0xA6); // 正常显示
  }
  if (mode == OLED_COLOR_REVERSED)
  {
    OLED_SendCmd(0xA7); // 反色显示
  }
}

// ========================== 显存操作函数 ==========================

/* ------------------------------------------------------------------
 * E1：脏区域跟踪 —— 只把"这一帧可能变化"的页/列重新发出去
 *
 * 记两套区间（每页一对，共 4×8 = 32 B RAM）：
 *   s_dirty_*  本帧画过的列范围
 *   s_prev_*   上一帧（已经上屏的那一帧）画过的列范围
 * 送屏取两者的并集：像素从 1 变 0 时本帧根本不会"画"它，但它在上帧画过，
 * 所以必须在并集里，否则屏幕上会留下残影。
 * 送屏成功后：prev = 当前帧画过的区域，dirty 清空。
 * ------------------------------------------------------------------ */
#define OLED_DIRTY_NONE 0xFF

static uint8_t s_dirty_lo[OLED_PAGE];
static uint8_t s_dirty_hi[OLED_PAGE];
static uint8_t s_prev_lo[OLED_PAGE];
static uint8_t s_prev_hi[OLED_PAGE];
static uint8_t s_dirty_inited = 0;
static uint8_t s_force_full   = 1;   /* 上电第一帧 / 断线恢复后整屏重刷 */

static void oled_dirty_reset(void)
{
  for (uint8_t i = 0; i < OLED_PAGE; i++)
  {
    s_dirty_lo[i] = OLED_DIRTY_NONE;
    s_dirty_hi[i] = 0;
    s_prev_lo[i]  = OLED_DIRTY_NONE;
    s_prev_hi[i]  = 0;
  }
  s_dirty_inited = 1;
}

/* 标脏：显存写入的唯一收口（SetPixel / SetByte* 都会走这里） */
static void oled_mark(uint8_t page, uint8_t column)
{
  if (page >= OLED_PAGE || column >= OLED_COLUMN)
  {
    return;
  }
  if (!s_dirty_inited)
  {
    oled_dirty_reset();
  }
  if (column < s_dirty_lo[page]) s_dirty_lo[page] = column;
  if (column > s_dirty_hi[page]) s_dirty_hi[page] = column;
}

/**
 * @brief 清空显存 绘制新的一帧
 * @note  刻意不碰脏标记：本帧被清掉的像素要在上一帧的标记里体现（见上），
 *        所以脏标记只在"成功上屏"后才清。
 */
void OLED_NewFrame()
{
  memset(OLED_GRAM, 0, sizeof(OLED_GRAM));
}

/**
 * @brief 查询屏幕当前是否被判为离线
 */
uint8_t OLED_IsOffline(void)
{
  return s_screen_dead;
}

/**
 * @brief 屏幕离线检查 + 定期自救
 * @return 1 = 可以继续送屏，0 = 本帧跳过
 */
static uint8_t oled_link_ready(void)
{
  if (!s_screen_dead)
  {
    return 1;
  }

  uint32_t now = HAL_GetTick();
  if ((now - s_last_recover) < OLED_RECOVER_PERIOD_MS)
  {
    return 0;                 /* 还没到重试时间：直接跳过，别拖慢 UI */
  }
  s_last_recover = now;
  s_i2c_fault    = 0;
  s_in_recover   = 1;
  OLED_I2C_BusRecover();      /* 9 个时钟 + 重配外设 */
  OLED_Init();                /* 屏重新上电；内部会调 ShowFrame，被 s_in_recover 挡掉 */
  s_in_recover   = 0;

  if (s_i2c_fault)
  {
    s_screen_dead = 1;        /* 还是不通，继续离线 */
    return 0;
  }

  s_screen_dead = 0;
  s_force_full  = 1;          /* 救回来了，整屏重刷一次 */
  return 1;
}

/**
 * @brief 将当前显存显示到屏幕上
 * @note  E1：只发有变化的页 + 列区间；E2：页/列地址命令合成一条 I2C 事务
 *        （原来每页要 3 条 2 字节命令 + 1 条 129 字节数据 = 4 个事务，
 *          整屏 32 个事务；现在每页最多 2 个事务，没变化的页直接跳过）
 */
void OLED_ShowFrame()
{
  static uint8_t sendBuffer[OLED_COLUMN + 1];
  uint8_t cmd[4];
  uint8_t ok = 1;

  if (s_in_recover)
  {
    return;                    /* 自救过程中的重入调用，忽略 */
  }
  if (!s_dirty_inited)
  {
    oled_dirty_reset();
  }
  if (!oled_link_ready())
  {
    return;
  }

  sendBuffer[0] = 0x40;        /* 控制字节：后面全是数据 */

  for (uint8_t i = 0; i < OLED_PAGE; i++)
  {
    uint8_t lo, hi;

    if (s_force_full)
    {
      lo = 0;
      hi = OLED_COLUMN - 1;
    }
    else
    {
      /* 本帧 + 上帧画过的区域取并集 */
      lo = (s_dirty_lo[i] < s_prev_lo[i]) ? s_dirty_lo[i] : s_prev_lo[i];
      hi = (s_dirty_hi[i] > s_prev_hi[i]) ? s_dirty_hi[i] : s_prev_hi[i];
      if (lo > hi)
      {
        continue;              /* 这一页这帧没变，一个字节都不用发 */
      }
    }

    cmd[0] = 0x00;                       /* 控制字节：命令 */
    cmd[1] = (uint8_t)(0xB0 | i);        /* 页地址 */
    cmd[2] = (uint8_t)(0x00 | (lo & 0x0Fu));  /* 列地址低 4 位 */
    cmd[3] = (uint8_t)(0x10 | (lo >> 4));     /* 列地址高 4 位 */
    if (oled_i2c_tx(cmd, 4u))
    {
      ok = 0;
      break;
    }

    memcpy(sendBuffer + 1, &OLED_GRAM[i][lo], (size_t)(hi - lo + 1u));
    if (oled_i2c_tx(sendBuffer, (uint16_t)(hi - lo + 2u)))
    {
      ok = 0;
      break;
    }
  }

  if (ok)
  {
    s_force_full = 0;
    for (uint8_t i = 0; i < OLED_PAGE; i++)
    {
      s_prev_lo[i] = s_dirty_lo[i];
      s_prev_hi[i] = s_dirty_hi[i];
      s_dirty_lo[i] = OLED_DIRTY_NONE;
      s_dirty_hi[i] = 0;
    }
  }
  else
  {
    s_screen_dead  = 1;
    s_last_recover = HAL_GetTick();
  }
}

/**
 * @brief 设置一个像素点
 * @param x 横坐标
 * @param y 纵坐标
 * @param color 颜色
 */
void OLED_SetPixel(uint8_t x, uint8_t y, OLED_ColorMode color)
{
  if (x >= OLED_COLUMN || y >= OLED_ROW)
    return;
  if (!color)
  {
    OLED_GRAM[y / 8][x] |= 1 << (y % 8);
  }
  else
  {
    OLED_GRAM[y / 8][x] &= ~(1 << (y % 8));
  }
  oled_mark((uint8_t)(y / 8), x);
}

/**
 * @brief 设置显存中一字节数据的某几位
 * @param page 页地址
 * @param column 列地址
 * @param data 数据
 * @param start 起始位
 * @param end 结束位
 * @param color 颜色
 * @note 此函数将显存中的某一字节的第start位到第end位设置为与data相同
 * @note start和end的范围为0-7, start必须小于等于end
 * @note 此函数与OLED_SetByte_Fine的区别在于此函数只能设置显存中的某一真实字节
 */
void OLED_SetByte_Fine(uint8_t page, uint8_t column, uint8_t data, uint8_t start, uint8_t end, OLED_ColorMode color)
{
  static uint8_t temp;
  if (page >= OLED_PAGE || column >= OLED_COLUMN)
    return;
  if (color)
    data = ~data;

  temp = data | (0xff << (end + 1)) | (0xff >> (8 - start));
  OLED_GRAM[page][column] &= temp;
  temp = data & ~(0xff << (end + 1)) & ~(0xff >> (8 - start));
  OLED_GRAM[page][column] |= temp;
  oled_mark(page, column);
  // 使用OLED_SetPixel实现
  // for (uint8_t i = start; i <= end; i++) {
  //   OLED_SetPixel(column, page * 8 + i, !((data >> i) & 0x01));
  // }
}

/**
 * @brief 设置显存中的一字节数据
 * @param page 页地址
 * @param column 列地址
 * @param data 数据
 * @param color 颜色
 * @note 此函数将显存中的某一字节设置为data的值
 */
void OLED_SetByte(uint8_t page, uint8_t column, uint8_t data, OLED_ColorMode color)
{
  if (page >= OLED_PAGE || column >= OLED_COLUMN)
    return;
  if (color)
    data = ~data;
  OLED_GRAM[page][column] = data;
  oled_mark(page, column);
}

/**
 * @brief 设置显存中的一字节数据的某几位
 * @param x 横坐标
 * @param y 纵坐标
 * @param data 数据
 * @param len 位数
 * @param color 颜色
 * @note 此函数将显存中从(x,y)开始向下数len位设置为与data相同
 * @note len的范围为1-8
 * @note 此函数与OLED_SetByte_Fine的区别在于此函数的横坐标和纵坐标是以像素为单位的, 可能出现跨两个真实字节的情况(跨页)
 */
void OLED_SetBits_Fine(uint8_t x, uint8_t y, uint8_t data, uint8_t len, OLED_ColorMode color)
{
  uint8_t page = y / 8;
  uint8_t bit = y % 8;
  if (bit + len > 8)
  {
    OLED_SetByte_Fine(page, x, data << bit, bit, 7, color);
    OLED_SetByte_Fine(page + 1, x, data >> (8 - bit), 0, len + bit - 1 - 8, color);
  }
  else
  {
    OLED_SetByte_Fine(page, x, data << bit, bit, bit + len - 1, color);
  }
  // 使用OLED_SetPixel实现
  // for (uint8_t i = 0; i < len; i++) {
  //   OLED_SetPixel(x, y + i, !((data >> i) & 0x01));
  // }
}

/**
 * @brief 设置显存中一字节长度的数据
 * @param x 横坐标
 * @param y 纵坐标
 * @param data 数据
 * @param color 颜色
 * @note 此函数将显存中从(x,y)开始向下数8位设置为与data相同
 * @note 此函数与OLED_SetByte的区别在于此函数的横坐标和纵坐标是以像素为单位的, 可能出现跨两个真实字节的情况(跨页)
 */
void OLED_SetBits(uint8_t x, uint8_t y, uint8_t data, OLED_ColorMode color)
{
  uint8_t page = y / 8;
  uint8_t bit = y % 8;
  OLED_SetByte_Fine(page, x, data << bit, bit, 7, color);
  if (bit)
  {
    OLED_SetByte_Fine(page + 1, x, data >> (8 - bit), 0, bit - 1, color);
  }
}

/**
 * @brief 设置一块显存区域
 * @param x 起始横坐标
 * @param y 起始纵坐标
 * @param data 数据的起始地址
 * @param w 宽度
 * @param h 高度
 * @param color 颜色
 * @note 此函数将显存中从(x,y)开始的w*h个像素设置为data中的数据
 * @note data的数据应该采用列行式排列
 */
void OLED_SetBlock(uint8_t x, uint8_t y, const uint8_t *data, uint8_t w, uint8_t h, OLED_ColorMode color)
{
  uint8_t fullRow = h / 8; // 完整的行数
  uint8_t partBit = h % 8; // 不完整的字节中的有效位数
  for (uint8_t i = 0; i < w; i++)
  {
    for (uint8_t j = 0; j < fullRow; j++)
    {
      OLED_SetBits(x + i, y + j * 8, data[i + j * w], color);
    }
  }
  if (partBit)
  {
    uint16_t fullNum = w * fullRow; // 完整的字节数
    for (uint8_t i = 0; i < w; i++)
    {
      OLED_SetBits_Fine(x + i, y + (fullRow * 8), data[fullNum + i], partBit, color);
    }
  }
  // 使用OLED_SetPixel实现
  // for (uint8_t i = 0; i < w; i++) {
  //   for (uint8_t j = 0; j < h; j++) {
  //     for (uint8_t k = 0; k < 8; k++) {
  //       if (j * 8 + k >= h) break; // 防止越界(不完整的字节
  //       OLED_SetPixel(x + i, y + j * 8 + k, !((data[i + j * w] >> k) & 0x01));
  //     }
  //   }
  // }
}

// ========================== 图形绘制函数 ==========================
/**
 * @brief 绘制一条线段
 * @param x1 起始点横坐标
 * @param y1 起始点纵坐标
 * @param x2 终止点横坐标
 * @param y2 终止点纵坐标
 * @param color 颜色
 * @note 此函数使用Bresenham算法绘制线段
 */
void OLED_DrawLine(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, OLED_ColorMode color)
{
  static uint8_t temp = 0;
  if (x1 == x2)
  {
    if (y1 > y2)
    {
      temp = y1;
      y1 = y2;
      y2 = temp;
    }
    for (uint8_t y = y1; y <= y2; y++)
    {
      OLED_SetPixel(x1, y, color);
    }
  }
  else if (y1 == y2)
  {
    if (x1 > x2)
    {
      temp = x1;
      x1 = x2;
      x2 = temp;
    }
    for (uint8_t x = x1; x <= x2; x++)
    {
      OLED_SetPixel(x, y1, color);
    }
  }
  else
  {
    // Bresenham直线算法
    int16_t dx = x2 - x1;
    int16_t dy = y2 - y1;
    int16_t ux = ((dx > 0) << 1) - 1;
    int16_t uy = ((dy > 0) << 1) - 1;
    int16_t x = x1, y = y1, eps = 0;
    dx = abs(dx);
    dy = abs(dy);
    if (dx > dy)
    {
      for (x = x1; x != x2; x += ux)
      {
        OLED_SetPixel(x, y, color);
        eps += dy;
        if ((eps << 1) >= dx)
        {
          y += uy;
          eps -= dx;
        }
      }
    }
    else
    {
      for (y = y1; y != y2; y += uy)
      {
        OLED_SetPixel(x, y, color);
        eps += dx;
        if ((eps << 1) >= dy)
        {
          x += ux;
          eps -= dy;
        }
      }
    }
  }
}

/**
 * @brief 绘制一个矩形
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param w 矩形宽度
 * @param h 矩形高度
 * @param color 颜色
 */
void OLED_DrawRectangle(uint8_t x, uint8_t y, uint8_t w, uint8_t h, OLED_ColorMode color)
{
  OLED_DrawLine(x, y, x + w, y, color);
  OLED_DrawLine(x, y + h, x + w, y + h, color);
  OLED_DrawLine(x, y, x, y + h, color);
  OLED_DrawLine(x + w, y, x + w, y + h, color);
}

/**
 * @brief 绘制一个填充矩形
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param w 矩形宽度
 * @param h 矩形高度
 * @param color 颜色
 */
void OLED_DrawFilledRectangle(uint8_t x, uint8_t y, uint8_t w, uint8_t h, OLED_ColorMode color)
{
  for (uint8_t i = 0; i < h; i++)
  {
    OLED_DrawLine(x, y + i, x + w, y + i, color);
  }
}

/**
 * @brief 绘制一个三角形
 * @param x1 第一个点横坐标
 * @param y1 第一个点纵坐标
 * @param x2 第二个点横坐标
 * @param y2 第二个点纵坐标
 * @param x3 第三个点横坐标
 * @param y3 第三个点纵坐标
 * @param color 颜色
 */
void OLED_DrawTriangle(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, uint8_t x3, uint8_t y3, OLED_ColorMode color)
{
  OLED_DrawLine(x1, y1, x2, y2, color);
  OLED_DrawLine(x2, y2, x3, y3, color);
  OLED_DrawLine(x3, y3, x1, y1, color);
}

/**
 * @brief 绘制一个填充三角形
 * @param x1 第一个点横坐标
 * @param y1 第一个点纵坐标
 * @param x2 第二个点横坐标
 * @param y2 第二个点纵坐标
 * @param x3 第三个点横坐标
 * @param y3 第三个点纵坐标
 * @param color 颜色
 */
void OLED_DrawFilledTriangle(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, uint8_t x3, uint8_t y3, OLED_ColorMode color)
{
  uint8_t a = 0, b = 0, y = 0, last = 0;
  if (y1 > y2)
  {
    a = y2;
    b = y1;
  }
  else
  {
    a = y1;
    b = y2;
  }
  y = a;
  for (; y <= b; y++)
  {
    if (y <= y3)
    {
      OLED_DrawLine(x1 + (y - y1) * (x2 - x1) / (y2 - y1), y, x1 + (y - y1) * (x3 - x1) / (y3 - y1), y, color);
    }
    else
    {
      last = y - 1;
      break;
    }
  }
  for (; y <= b; y++)
  {
    OLED_DrawLine(x2 + (y - y2) * (x3 - x2) / (y3 - y2), y, x1 + (y - last) * (x3 - x1) / (y3 - last), y, color);
  }
}

/**
 * @brief 绘制一个圆
 * @param x 圆心横坐标
 * @param y 圆心纵坐标
 * @param r 圆半径
 * @param color 颜色
 * @note 此函数使用Bresenham算法绘制圆
 */
void OLED_DrawCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color)
{
  int16_t a = 0, b = r, di = 3 - (r << 1);
  while (a <= b)
  {
    OLED_SetPixel(x - b, y - a, color);
    OLED_SetPixel(x + b, y - a, color);
    OLED_SetPixel(x - a, y + b, color);
    OLED_SetPixel(x - b, y - a, color);
    OLED_SetPixel(x - a, y - b, color);
    OLED_SetPixel(x + b, y + a, color);
    OLED_SetPixel(x + a, y - b, color);
    OLED_SetPixel(x + a, y + b, color);
    OLED_SetPixel(x - b, y + a, color);
    a++;
    if (di < 0)
    {
      di += 4 * a + 6;
    }
    else
    {
      di += 10 + 4 * (a - b);
      b--;
    }
    OLED_SetPixel(x + a, y + b, color);
  }
}

/**
 * @brief 绘制一个填充圆
 * @param x 圆心横坐标
 * @param y 圆心纵坐标
 * @param r 圆半径
 * @param color 颜色
 * @note 此函数使用Bresenham算法绘制圆
 */
void OLED_DrawFilledCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color)
{
  int16_t a = 0, b = r, di = 3 - (r << 1);
  while (a <= b)
  {
    for (int16_t i = x - b; i <= x + b; i++)
    {
      OLED_SetPixel(i, y + a, color);
      OLED_SetPixel(i, y - a, color);
    }
    for (int16_t i = x - a; i <= x + a; i++)
    {
      OLED_SetPixel(i, y + b, color);
      OLED_SetPixel(i, y - b, color);
    }
    a++;
    if (di < 0)
    {
      di += 4 * a + 6;
    }
    else
    {
      di += 10 + 4 * (a - b);
      b--;
    }
  }
}

/**
 * @brief 绘制一个椭圆
 * @param x 椭圆中心横坐标
 * @param y 椭圆中心纵坐标
 * @param a 椭圆长轴
 * @param b 椭圆短轴
 */
void OLED_DrawEllipse(uint8_t x, uint8_t y, uint8_t a, uint8_t b, OLED_ColorMode color)
{
  int xpos = 0, ypos = b;
  int a2 = a * a, b2 = b * b;
  int d = b2 + a2 * (0.25 - b);
  while (a2 * ypos > b2 * xpos)
  {
    OLED_SetPixel(x + xpos, y + ypos, color);
    OLED_SetPixel(x - xpos, y + ypos, color);
    OLED_SetPixel(x + xpos, y - ypos, color);
    OLED_SetPixel(x - xpos, y - ypos, color);
    if (d < 0)
    {
      d = d + b2 * ((xpos << 1) + 3);
      xpos += 1;
    }
    else
    {
      d = d + b2 * ((xpos << 1) + 3) + a2 * (-(ypos << 1) + 2);
      xpos += 1, ypos -= 1;
    }
  }
  d = b2 * (xpos + 0.5) * (xpos + 0.5) + a2 * (ypos - 1) * (ypos - 1) - a2 * b2;
  while (ypos > 0)
  {
    OLED_SetPixel(x + xpos, y + ypos, color);
    OLED_SetPixel(x - xpos, y + ypos, color);
    OLED_SetPixel(x + xpos, y - ypos, color);
    OLED_SetPixel(x - xpos, y - ypos, color);
    if (d < 0)
    {
      d = d + b2 * ((xpos << 1) + 2) + a2 * (-(ypos << 1) + 3);
      xpos += 1, ypos -= 1;
    }
    else
    {
      d = d + a2 * (-(ypos << 1) + 3);
      ypos -= 1;
    }
  }
}

/**
 * @brief 绘制一张图片
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param img 图片
 * @param color 颜色
 */
void OLED_DrawImage(uint8_t x, uint8_t y, const Image *img, OLED_ColorMode color)
{
  OLED_SetBlock(x, y, img->data, img->w, img->h, color);
}

// ================================ 文字绘制 ================================

/**
 * @brief 绘制一个ASCII字符
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param ch 字符
 * @param font 字体
 * @param color 颜色
 */
void OLED_PrintASCIIChar(uint8_t x, uint8_t y, char ch, const ASCIIFont *font, OLED_ColorMode color)
{
  OLED_SetBlock(x, y, font->chars + (ch - ' ') * (((font->h + 7) / 8) * font->w), font->w, font->h, color);
}

/**
 * @brief 绘制一个ASCII字符串
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param str 字符串
 * @param font 字体
 * @param color 颜色
 */
void OLED_PrintASCIIString(uint8_t x, uint8_t y, char *str, const ASCIIFont *font, OLED_ColorMode color)
{
  uint8_t x0 = x;
  while (*str)
  {
    OLED_PrintASCIIChar(x0, y, *str, font, color);
    x0 += font->w;
    str++;
  }
}

/**
 * @brief 获取UTF-8编码的字符长度
 */
uint8_t _OLED_GetUTF8Len(char *string)
{
  if ((string[0] & 0x80) == 0x00)
  {
    return 1;
  }
  else if ((string[0] & 0xE0) == 0xC0)
  {
    return 2;
  }
  else if ((string[0] & 0xF0) == 0xE0)
  {
    return 3;
  }
  else if ((string[0] & 0xF8) == 0xF0)
  {
    return 4;
  }
  return 0;
}

/**
 * @brief 绘制字符串
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param str 字符串
 * @param font 字体
 * @param color 颜色
 *
 * @note 为保证字符串中的中文会被自动识别并绘制, 需:
 * 1. 编译器字符集设置为UTF-8
 * 2. 使用波特律动LED取模工具生成字模(https://led.baud-dance.com)
 */
/**
 * @brief 绘制字符串
 * @param x 起始点横坐标
 * @param y 起始点纵坐标
 * @param str 字符串
 * @param font 字体
 * @param color 颜色
 *
 * @note 为保证字符串中的中文会被自动识别并绘制, 需:
 * 1. 编译器字符集设置为UTF-8
 * 2. 使用波特律动LED取模工具生成字模(https://led.baud-dance.com)
 */
void OLED_PrintString(uint8_t x, uint8_t y, char *str, const Font *font, OLED_ColorMode color)
{
  uint16_t i = 0;                                       // 字符串索引
  uint8_t oneLen = (((font->h + 7) / 8) * font->w) + 4; // 一个字模占多少字节
  uint8_t found;                                        // 是否找到字模
  uint8_t utf8Len;                                      // UTF-8编码长度
  uint8_t *head;                                        // 字模头指针
  while (str[i])
  {
    found = 0;
    utf8Len = _OLED_GetUTF8Len(str + i);
    if (utf8Len == 0)
      break; // 有问题的UTF-8编码

    // 寻找字符  TODO 优化查找算法, 二分查找或者hash
    for (uint8_t j = 0; j < font->len; j++)
    {
      head = (uint8_t *)(font->chars) + (j * oneLen);
      if (memcmp(str + i, head, utf8Len) == 0)
      {
        OLED_SetBlock(x, y, head + 4, font->w, font->h, color);
        // 移动光标
        x += font->w;
        i += utf8Len;
        found = 1;
        break;
      }
    }

    // 若未找到字模,且为ASCII字符, 则缺省显示ASCII字符
    if (found == 0)
    {
      if (utf8Len == 1)
      {
        OLED_PrintASCIIChar(x, y, str[i], font->ascii, color);
        // 移动光标
        x += font->ascii->w;
        i += utf8Len;
      }
      else
      {
        OLED_PrintASCIIChar(x, y, ' ', font->ascii, color);
        x += font->ascii->w;
        i += utf8Len;
      }
    }
  }
}
