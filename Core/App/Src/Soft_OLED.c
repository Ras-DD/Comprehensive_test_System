#include "Soft_OLED.h"
#include <string.h>

/* ============================================================
 * 1. 型号参数表
 * ============================================================ */
static const OLED_ModelCfg s_model_cfgs[OLED_MODEL_COUNT] =
{
    /*                  w    h  pg  off  mux   com   seg   scan  family */
    /* SSD1306 0.96" */ { 128, 64, 8,  0, 0x3F, 0x12, 0xA1, 0xC8, OLED_DRV_SSD1306 },
    /* SSD1306 0.91" */ { 128, 32, 4,  0, 0x1F, 0x02, 0xA1, 0xC8, OLED_DRV_SSD1306 },
    /* SSD1306 0.66" */ {  64, 48, 6, 32, 0x2F, 0x12, 0xA1, 0xC8, OLED_DRV_SSD1306 },
    /* SH1106  1.3"  */ { 128, 64, 8,  2, 0x3F, 0x12, 0xA1, 0xC8, OLED_DRV_SH1106  },
    /* SSD1309 1.54" */ { 128, 64, 8,  0, 0x3F, 0x12, 0xA1, 0xC8, OLED_DRV_SSD1306 },
};

/* ============================================================
 * 2. 运行时状态
 * ============================================================ */
static const OLED_Bus      *s_bus = NULL;
static const OLED_ModelCfg *s_cfg = &s_model_cfgs[0];

/* 显存：最大 128×64。
 * C1：直接复用 User_OLED.c 里的 OLED_GRAM（同样是 8 页 × 128 列、同样的布局），
 *     省下 1024 B RAM。软件屏页和硬件屏页不会同时刷新，共用一块显存是安全的。 */
#define s_gram OLED_GRAM

uint8_t SoftOLED_GetWidth(void)  { return s_cfg->w; }
uint8_t SoftOLED_GetHeight(void) { return s_cfg->h; }

/* ============================================================
 * 3. 初始化序列（各驱动族不同，只通过 s_bus->write_cmd 发）
 * ============================================================ */
static void SoftOLED_InitSeq_SSD1306(const OLED_ModelCfg *c)
{
    s_bus->write_cmd(0xAE);
    s_bus->write_cmd(0xD5); s_bus->write_cmd(0x80);
    s_bus->write_cmd(0xA8); s_bus->write_cmd(c->mux);
    s_bus->write_cmd(0xD3); s_bus->write_cmd(0x00);
    s_bus->write_cmd(0x40);
    s_bus->write_cmd(0x8D); s_bus->write_cmd(0x14);     /* 电荷泵开 */
    s_bus->write_cmd(0x20); s_bus->write_cmd(0x00);     /* 水平寻址 */
    s_bus->write_cmd(c->seg_remap);
    s_bus->write_cmd(c->com_scan);
    s_bus->write_cmd(0xDA); s_bus->write_cmd(c->com_pins);
    s_bus->write_cmd(0x81); s_bus->write_cmd(0xCF);
    s_bus->write_cmd(0xD9); s_bus->write_cmd(0xF1);
    s_bus->write_cmd(0xDB); s_bus->write_cmd(0x40);
    s_bus->write_cmd(0xA4);
    s_bus->write_cmd(0xA6);
    s_bus->write_cmd(0x2E);
    s_bus->write_cmd(0xAF);
}

static void SoftOLED_InitSeq_SH1106(const OLED_ModelCfg *c)
{
    s_bus->write_cmd(0xAE);
    s_bus->write_cmd(0xD5); s_bus->write_cmd(0x80);
    s_bus->write_cmd(0xA8); s_bus->write_cmd(c->mux);
    s_bus->write_cmd(0xD3); s_bus->write_cmd(0x00);
    s_bus->write_cmd(0x40);
    s_bus->write_cmd(0x8D); s_bus->write_cmd(0x8B);     /* DC-DC 开 */
    s_bus->write_cmd(c->seg_remap);
    s_bus->write_cmd(c->com_scan);
    s_bus->write_cmd(0xDA); s_bus->write_cmd(c->com_pins);
    s_bus->write_cmd(0x81); s_bus->write_cmd(0xCF);
    s_bus->write_cmd(0xD9); s_bus->write_cmd(0x22);
    s_bus->write_cmd(0xDB); s_bus->write_cmd(0x35);
    s_bus->write_cmd(0xA4);
    s_bus->write_cmd(0xA6);
    s_bus->write_cmd(0xAF);
}

/* ============================================================
 * 4. 应用层初始化
 * ============================================================ */
uint8_t SoftOLED_Init(const OLED_Bus *bus, OLED_Model model, uint8_t i2c_addr)
{
    if (!bus || !bus->init || !bus->write_cmd || !bus->write_data) return 1;
    if (model >= OLED_MODEL_COUNT) return 1;

    s_bus = bus;
    s_cfg = &s_model_cfgs[model];

    if (bus->init(s_cfg, i2c_addr)) return 1;

    switch (s_cfg->family)
    {
    case OLED_DRV_SSD1306: SoftOLED_InitSeq_SSD1306(s_cfg); break;
    case OLED_DRV_SH1106:  SoftOLED_InitSeq_SH1106(s_cfg);  break;
    default: return 1;
    }

    SoftOLED_NewFrame();
    SoftOLED_ShowFrame();

    s_bus->write_cmd(0xAF);
    return 0;
}

/* ============================================================
 * 5. 显存 & 刷屏
 * ============================================================ */
void SoftOLED_NewFrame(void)
{
    memset(s_gram, 0, sizeof(s_gram));
}

static void SoftOLED_SetPos(uint8_t page, uint8_t col)
{
    uint8_t c = col + s_cfg->col_offset;

    s_bus->write_cmd(0xB0 | (page & 0x07));
    s_bus->write_cmd(0x10 | ((c >> 4) & 0x0F));
    s_bus->write_cmd(0x00 | (c & 0x0F));
}

void SoftOLED_ShowFrame(void)
{
    if (!s_bus) return;

    for (uint8_t page = 0; page < s_cfg->pages; page++)
    {
        SoftOLED_SetPos(page, 0);
        s_bus->write_data(s_gram[page], s_cfg->w);
    }
}

/* ============================================================
 * 6. 绘图
 * ============================================================ */
void SoftOLED_SetPixel(uint8_t x, uint8_t y, OLED_ColorMode color)
{
    if (x >= s_cfg->w || y >= s_cfg->h) return;

    if (!color) s_gram[y / 8][x] |=  (1 << (y % 8));
    else        s_gram[y / 8][x] &= ~(1 << (y % 8));
}

void SoftOLED_DrawCircle(uint8_t x, uint8_t y, uint8_t r, OLED_ColorMode color)
{
    int16_t a = 0, b = r, di = 3 - (r << 1);
    while (a <= b)
    {
        SoftOLED_SetPixel(x - b, y - a, color);
        SoftOLED_SetPixel(x + b, y - a, color);
        SoftOLED_SetPixel(x - a, y + b, color);
        SoftOLED_SetPixel(x - a, y - b, color);
        SoftOLED_SetPixel(x + b, y + a, color);
        SoftOLED_SetPixel(x + a, y - b, color);
        SoftOLED_SetPixel(x + a, y + b, color);
        SoftOLED_SetPixel(x - b, y + a, color);
        a++;
        if (di < 0) di += 4 * a + 6;
        else        { di += 10 + 4 * (a - b); b--; }
    }
}

/* 把一字节数据从 (x,y) 向下写 8 位（跨页） */
static void SoftOLED_SetBits(uint8_t x, uint8_t y, uint8_t data, OLED_ColorMode color)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        if (y + i >= s_cfg->h) break;
        if ((data >> i) & 0x01) SoftOLED_SetPixel(x, y + i, color);
        else                    SoftOLED_SetPixel(x, y + i,
                                   color == OLED_COLOR_NORMAL ? OLED_COLOR_REVERSED
                                                              : OLED_COLOR_NORMAL);
    }
}

void SoftOLED_DrawImage(uint8_t x, uint8_t y, const Image *img, OLED_ColorMode color)
{
    for (uint8_t col = 0; col < img->w; col++)
    {
        for (uint8_t row = 0; row < img->h / 8; row++)
        {
            SoftOLED_SetBits(x + col, y + row * 8,
                             img->data[col + row * img->w], color);
        }
    }
}

/* ============================================================
 * 7. 文字
 * ============================================================ */
void SoftOLED_PrintASCIIString(uint8_t x, uint8_t y, char *str,
                               const ASCIIFont *font, OLED_ColorMode color)
{
    while (*str)
    {
        const uint8_t *ch = font->chars + (*str - ' ') * (((font->h + 7) / 8) * font->w);

        for (uint8_t col = 0; col < font->w; col++)
        {
            for (uint8_t row = 0; row < font->h / 8; row++)
            {
                SoftOLED_SetBits(x + col, y + row * 8,
                                 ch[col + row * font->w], color);
            }
        }
        x += font->w;
        str++;
    }
}

static uint8_t _SoftOLED_GetUTF8Len(char *s)
{
    if ((s[0] & 0x80) == 0x00) return 1;
    if ((s[0] & 0xE0) == 0xC0) return 2;
    if ((s[0] & 0xF0) == 0xE0) return 3;
    if ((s[0] & 0xF8) == 0xF0) return 4;
    return 0;
}

void SoftOLED_PrintString(uint8_t x, uint8_t y, char *str,
                          const Font *font, OLED_ColorMode color)
{
    uint16_t i = 0;
    uint8_t  oneLen = (((font->h + 7) / 8) * font->w) + 4;

    while (str[i])
    {
        uint8_t utf8Len = _SoftOLED_GetUTF8Len(str + i);
        if (utf8Len == 0) break;

        uint8_t found = 0;
        for (uint8_t j = 0; j < font->len; j++)
        {
            const uint8_t *head = font->chars + j * oneLen;
            if (memcmp(str + i, head, utf8Len) == 0)
            {
                const uint8_t *data = head + 4;
                for (uint8_t col = 0; col < font->w; col++)
                {
                    for (uint8_t row = 0; row < font->h / 8; row++)
                    {
                        SoftOLED_SetBits(x + col, y + row * 8,
                                         data[col + row * font->w], color);
                    }
                }
                x += font->w;
                i += utf8Len;
                found = 1;
                break;
            }
        }

        if (!found)
        {
            if (utf8Len == 1)
            {
                SoftOLED_PrintASCIIString(x, y, str + i, font->ascii, color);
                x += font->ascii->w;
            }
            i += utf8Len;
        }
    }
}

/* ============================================================
 * 8. 测试图案：图 / 圆 / 字
 * ============================================================ */
void SoftOLED_Test(void)
{
    static uint8_t pattern = 0;
    const uint8_t W = s_cfg->w;
    const uint8_t H = s_cfg->h;

    SoftOLED_NewFrame();

    switch (pattern)
    {
    case 0:  /* 画图：居中 */
        if (DC_rasImg.w <= W && DC_rasImg.h <= H)
            SoftOLED_DrawImage((W - DC_rasImg.w) / 2,
                               (H - DC_rasImg.h) / 2,
                               &DC_rasImg, OLED_COLOR_NORMAL);
        break;

    case 1:  /* 画圆：同心 */
        for (uint8_t r = 4; r < (W < H ? W : H) / 2; r += 8)
            SoftOLED_DrawCircle(W / 2, H / 2, r, OLED_COLOR_NORMAL);
        break;

    case 2:  /* 写字：汉字 + ASCII */
        SoftOLED_PrintString((W - 4 * 16) / 2, H / 2 - 16,
                             "屏幕测试", &font16x16, OLED_COLOR_NORMAL);
        SoftOLED_PrintASCIIString((W - 2 * font16x16.ascii->w) / 2,
                                  H / 2,
                                  "OK", font16x16.ascii, OLED_COLOR_NORMAL);
        break;
    }

    SoftOLED_ShowFrame();
    pattern = (pattern + 1) % 3;
}