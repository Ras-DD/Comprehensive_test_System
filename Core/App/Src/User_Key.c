#include "User_Key.h"

#define KEY1_READ() (HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET)
#define KEY2_READ() (HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin) == GPIO_PIN_RESET)

#define KEY_ENC_COUNT_GET() (__HAL_TIM_GET_COUNTER(&htim3))

/* ============================================================
 * 编码器
 *
 * 修正（BUG-1）：TIM3 是 16 位计数器，原来用 uint8_t 接计数器值，
 * 每 256 个计数就绕过一次，`(int16_t)(now - s_last)` 算出来的增量
 * 会在跨 255→0 时突然变成 -245 之类，表现为"快速拧动时跳项/反向"。
 * 现在用 uint16_t 让硬件计数器的自然回绕直接生效，累加器用 int32_t
 * 防止任务被抢占后 delta 很大时 int8 溢出。
 * ============================================================ */
static void Key_ENC(void)
{
    static uint16_t s_last   = 0;
    static int32_t  s_acc    = 0;
    static uint8_t  s_inited = 0;

    Key_type keyState = KeyNone;
    uint16_t now      = (uint16_t)KEY_ENC_COUNT_GET();

    if (!s_inited) {
        s_last   = now;
        s_acc    = 0;
        s_inited = 1;
        return;
    }

    /* 16 位无符号相减 = 模 2^16 的差值，正好等价于计数器的自然回绕 */
    int16_t delta = (int16_t)(uint16_t)(now - s_last);
    s_last = now;
    s_acc += (int32_t)delta;

    /* 一次最多补 8 个事件（队列深度就是 8），避免长时间被抢占后
     * 瞬间往队列里塞上百条，反而更难用 */
    if (s_acc > 32)  s_acc = 32;
    if (s_acc < -32) s_acc = -32;

    while (s_acc >= 4)
    {
        s_acc -= 4;
        keyState = Key_ENC_PLUS;
        osMessageQueuePut(KeyQueueHandle, &keyState, 0, 0);
    }

    while (s_acc <= -4)
    {
        s_acc += 4;
        keyState = Key_ENC_MINUS;
        osMessageQueuePut(KeyQueueHandle, &keyState, 0, 0);
    }
}

/* ============================================================
 * 按键：每键独立状态机 + 按下沿触发
 *
 * 状态流转：
 *   RELEASED  --按下稳定-->  PRESS_DEB  --消抖完成--> PRESSED（← 只触发一次）
 *   PRESSED   --松开检测-->  RELEASE_DEB --松开稳定--> RELEASED
 *   RELEASE_DEB 中若弹跳成按下 → 回 PRESSED（不重复触发）
 *
 * 关键点：
 *   1. 触发只在 RELEASED → PRESSED 那一次，之后按住/弹跳都不触发
 *   2. K1、K2 独立，K1 松手时按 K2 不会丢
 *   3. 消抖 10ms，响应快；松开消抖 10ms，连按不受影响
 * ============================================================ */
#define KEY_DEBOUNCE_CNT   3    /* 3 × 5ms = 15ms */

typedef enum
{
    KS_RELEASED = 0,    /* 空闲，等待按下 */
    KS_PRESS_DEB,       /* 按下消抖中 */
    KS_PRESSED,         /* 已确认按下，已经触发过 */
    KS_RELEASE_DEB,     /* 松开消抖中 */
} KeyState;

typedef struct
{
    Key_type key;       /* 触发时 put 进队列的值 */
    KeyState state;
    uint8_t  cnt;       /* 消抖计数 */
} KeySlot;

static KeySlot s_keys[2] =
{
    { Key1, KS_RELEASED, 0 },
    { Key2, KS_RELEASED, 0 },
};

static void Key_CheckOne(KeySlot *s, uint8_t raw)
{
    switch (s->state)
    {
    /* ---- 空闲：等按下 ---- */
    case KS_RELEASED:
        if (raw)
        {
            s->cnt   = 1;
            s->state = KS_PRESS_DEB;
        }
        break;

    /* ---- 按下消抖 ---- */
    case KS_PRESS_DEB:
        if (raw)
        {
            if (++s->cnt >= KEY_DEBOUNCE_CNT)
            {
                /* ← 唯一触发点 */
                Key_type k = s->key;
                osMessageQueuePut(KeyQueueHandle, &k, 0, 0);

                s->cnt   = 0;
                s->state = KS_PRESSED;
            }
        }
        else
        {
            /* 只是抖动，回到空闲，重新来 */
            s->cnt   = 0;
            s->state = KS_RELEASED;
        }
        break;

    /* ---- 已按下：等松开（按住不重复触发） ---- */
    case KS_PRESSED:
        if (!raw)
        {
            s->cnt   = 1;
            s->state = KS_RELEASE_DEB;
        }
        break;

    /* ---- 松开消抖 ---- */
    case KS_RELEASE_DEB:
        if (raw)
        {
            /* 松手弹跳 → 回到 PRESSED（不再触发） */
            s->cnt   = 0;
            s->state = KS_PRESSED;
        }
        else if (++s->cnt >= KEY_DEBOUNCE_CNT)
        {
            /* 真正松开，回到空闲，准备下次触发 */
            s->cnt   = 0;
            s->state = KS_RELEASED;
        }
        break;
    }
}

static void Key_Check(void)
{
    Key_CheckOne(&s_keys[0], KEY1_READ() ? 1 : 0);
    Key_CheckOne(&s_keys[1], KEY2_READ() ? 1 : 0);
}

/* ============================================================
 * 任务入口
 * ============================================================ */
void StartKeyTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        Key_Check();
        Key_ENC();
        osDelay(5);      /* 5ms 采样，200Hz */
    }
}