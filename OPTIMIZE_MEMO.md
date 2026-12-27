# 优化备忘录（待重新应用）

> **这份文件是给"未来的我"看的施工图，不是现在的代码说明。**
>
> - 生成时间：2026-02（优化实施并验证构建之后）
> - 当前状态：**改动已实施过一次、并已由用户回退**。代码应回到"优化前"状态。
> - 用途：等功能全部做完以后，按本文档逐条重新应用优化。
> - 与 `README.md` 的关系：`README.md` 第 11 节记录的是**优化前**的资源数据；本文档 §6 记录优化后应有的数字。两者不冲突，本文档的数字优先。
>
> **读完这一节就可以开始干活了**，细节按需往后翻：
>
> 1. §1 背景（项目是什么、当时什么症状、什么环境）
> 2. §2 发现（6 个具体问题 + 证据，含资源大户清单）
> 3. §3 改动清单（16 条，按类型编号，每条含"改前 / 改后 / 为什么 / 收益 / 风险"）
> 4. §5 **冲突预警（最重要）** —— 你新加的功能可能和哪条优化打架
> 5. §6 验证关卡 —— 应用完必须对上的数字

---

## 目录

- [0. TL;DR 给未来的我](#0-tldr-给未来的我)
- [1. 背景](#1-背景)
  - [1.1 项目是什么](#11-项目是什么)
  - [1.2 已有功能盘点](#12-已有功能盘点)
  - [1.3 当时的问题：三个症状](#13-当时的问题三个症状)
  - [1.4 当时的资源状况（基线）](#14-当时的资源状况基线)
  - [1.5 当时的构建环境](#15-当时的构建环境)
- [2. 发现](#2-发现)
  - [F-1 I2C 无限等待](#f-1-i2c-无限等待卡死主因)
  - [F-2 任务栈溢出且无检查](#f-2-任务栈溢出且无检查静默型)
  - [F-3 创建失败不检查](#f-3-创建失败不检查)
  - [F-4 编码器 8 位截断](#f-4-编码器计数被截断成-8-位)
  - [F-5 PWM 100% 档失效](#f-5-pwm-100-档反而输出-0)
  - [F-6 64 位除法](#f-6-一个-64-位除法拖进-754b-库函数)
  - [F-7 RAM 大户清单](#f-7-ram-大户清单基线)
  - [F-8 FLASH 大户清单](#f-8-flash-大户清单基线)
  - [F-9 干扰项](#f-9-干扰项不是-bug-但容易误判)
- [3. 改动清单](#3-改动清单)
  - [3.1 卡死类 FIX](#31-卡死类-fix)
  - [3.2 缺陷类 BUG](#32-缺陷类-bug)
  - [3.3 RAM 类](#33-ram-类)
  - [3.4 FLASH 类](#34-flash-类)
  - [3.5 健壮性类 ROB](#35-健壮性类-rob)
  - [3.6 构建类 BUILD](#36-构建类-build)
  - [3.7 清理类 CLEAN](#37-清理类-clean)
- [4. 应用顺序与依赖](#4-应用顺序与依赖)
- [5. 冲突预警（新功能 vs 本条优化）](#5-冲突预警新功能-vs-本条优化)
- [6. 验证关卡](#6-验证关卡)
- [7. 关于回退](#7-关于回退)
- [8. 当时评估过但没做的事](#8-当时评估过但没做的事)
- [9. 遗留问题与待确认](#9-遗留问题与待确认)

---

## 0. TL;DR 给未来的我

一句话：**卡死是"三重根因"叠加，不是单点 bug**。只修 I2C 超时、或只加大栈，都治不干净。三处必须一起改：

1. **`OLED_Send()` 用 `HAL_MAX_DELAY` 等 I2C** → 改成 20ms 超时 + 失败后手动解锁总线（§3.1 FIX-1）
2. **三个任务栈都是 `128*4 = 512B`，且 `configCHECK_FOR_STACK_OVERFLOW` 没开** → MenuTask 提到 1024B + 开检查（§3.1 FIX-2）
3. **`osThreadNew` 返回值不检查** → 加检查 + 失败快闪停机（§3.1 FIX-3）

顺手修了 3 个隐蔽 bug（编码器跳变、PWM 100% 档失效、64 位除法），并按"关闭未用内核功能 → 合并重复缓存 → 收紧链接脚本 → 换掉 printf → `-O0` 换 `-Og`"的顺序降了 4.9KB RAM / 17.6KB Flash。

**两个必须对上的验证数字**（§6）：
- 源码改动 + `-O0` → `RAM 7496 B (36.60%)` / `FLASH 46760 B (71.35%)`
- 源码改动 + `-Og` → `RAM 7472 B (36.48%)` / `FLASH 33736 B (51.48%)`

---

## 1. 背景

### 1.1 项目是什么

一块**自制 STM32F103 综合测试仪**：用一块 128×64 OLED + 一个 EC11 编码器 + 两个按键，做一个"仪表盘菜单"，菜单里挂各种硬件测试项（PWM 输出、舵机、步进电机、串口、超声波、红外灰度、OLED 屏测试）。

| 项 | 内容 |
|----|------|
| MCU | STM32F103C8T6（Cortex-M3，LQFP48，**64KB Flash / 20KB RAM**） |
| 时钟 | HSE 8MHz × PLL9 → SYSCLK 72MHz，APB1 36MHz、APB2 72MHz |
| RTOS | FreeRTOS 内核 + **CMSIS-RTOS2 包装层**（CubeMX 生成），heap_4 |
| HAL | STM32Cube FW_F1 V1.8.7（CubeMX 6.17.0 生成） |
| 构建 | 纯 CMake + Ninja + `arm-none-eabi-gcc`，工具链文件 `cmake/gcc-arm-none-eabi.cmake` |
| C 库 | **newlib-nano**（链接 `--specs=nano.specs`）—— 这一点很关键，见 F-8 |
| 输入 | EC11 编码器（TIM3 硬件编码器模式，PB4/PB5）+ KEY1/KEY2（PB10/PB11，低有效） |
| 显示 | SSD1306 128×64，**硬件 I2C1（PB8/PB9）** |
| 输出 | TIM2 CH1/CH2 电机 PWM、CH3/CH4 测试 PWM；TIM1 CH1 舵机 50Hz、CH4 步进脉冲 |
| 预留 | 超声波（PB7 TRIG / PB12 ECHO）、红外（PB13）、串口（PA9/PA10，115200） |

**软件架构（一句话）**：单向数据流。

```
硬件中断/轮询 → Key.c 归一化成 Key_type → KeyQueue(深8) → Menu.c 分发 → 功能页改状态 → OLED_ShowFrame()
```

- `Core/App/` 是用户代码层，`Core/Src|Inc` 是 CubeMX 生成层（`main.c`、外设 `MspInit`）。
- 菜单框架是**页面栈**：`FuncPage`（函数页，有 `render` / `on_key` / `on_back` / `refresh_ms`）和 `MenuItem`（菜单项，可挂子菜单或函数页），栈深 `PAGE_STACK_MAX = 6`。
- 两套并存的 OLED 驱动：`OLED.c`（移植自波特律动 keysking 库，固定硬件 I2C1，画系统 UI）和 `Soft_OLED.c`（型号可切换 + 总线抽象，I2C/SPI 二选一，只给"屏测试"页用）。

### 1.2 已有功能盘点

| # | 主菜单项 | 状态 | 代码位置 |
|---|----------|------|----------|
| 1 | PWM 输出 | 子菜单：电机测试 / PWM 参数（频率可调、占空比 0~100 实时调、开关） | `Core/App/Src/Menu_Motor.c` |
| 2 | OLED 显示 | 子菜单：OLED 信息（运行秒数）/ I2C 屏测试（5 型号）/ SPI 屏测试 | `Core/App/Src/Menu_OLED.c` |
| 3 | 舵机控制 | 独立函数页：2.5%~12.5% 占空比、0.25% 步进、带进度条 | `Core/App/Src/Menu_Servo.c` |
| 4 | 步进电机 | **空占位**（`sub_items = NULL`） | 待做 |
| 5 | 串口通信 | **空占位** | 待做 |
| 6 | 超声波 | **空占位** | 待做 |
| 7 | 红外灰度 | **空占位** | 待做 |

> 优化当时 4~7 项全是空壳，选中按 Key1 无反应。**这就是"还不该优化、先做功能"的原因** —— 等功能填满，RAM/Flash 的账要重算（新增功能页会带新的静态变量、新的绘图调用、可能要新任务）。本文档的价值在于"问题清单和手法"是可复用的，不是把数字钉死。

### 1.3 当时的问题：三个症状

1. **RAM 占 60.51%（12,392 B / 20 KB）**
2. **Flash 占 78.33%（51,336 B / 64 KB）**
3. **实际运行偶尔卡死** —— 用户原话："实际运行的时候偶尔还会程序卡死"

第 3 条是最麻烦的：频率不高、无法稳定复现、断电重启就好。这类症状在裸机/RTOS 上通常只有三个来源：**死等外设**、**栈溢出踩内存**、**资源耗尽后带着残缺状态继续跑**。后来证实三个全中（§2）。

### 1.4 当时的资源状况（基线）

`arm-none-eabi-size` / `size -A` / `nm -S` 实测（Debug `-O0 -g3`）：

```
Memory region   Used Size   Region Size   %age Used
RAM:              12392 B       20 KB      60.51%
FLASH:            51336 B       64 KB      78.33%
```

分段：

| 段 | 大小 |
|----|------|
| `.isr_vector` | 268 |
| `.text` | 44,304 |
| `.rodata` | 6,600 |
| `.ARM` / `.init_array` / `.fini_array` | 8 / 4 / 4 |
| `.data` | 144 |
| `.bss` | 10,708 |
| `._user_heap_stack` | 1,540 |

> `._user_heap_stack` = 链接脚本里 `_Min_Heap_Size 0x200`(512) + `_Min_Stack_Size 0x400`(1024) + 对齐。这块**不是真实需求**，只是链接脚本的保底，见 RAM-5。

### 1.5 当时的构建环境

- 工具链：`arm-none-eabi-gcc` 14.3.1（`C:\ST\STM32CubeCLT_1.21.0\GNU-tools-for-STM32\bin`），CMake + Ninja 同属 STM32CubeCLT。
- **构建命令**（建议在工作区外建构建目录，别污染工程）：

```bash
cmake -S <项目根> -B <工作区外的目录> -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=<项目根>/cmake/gcc-arm-none-eabi.cmake \
      -DCMAKE_BUILD_TYPE=Debug
cmake --build <工作区外的目录>
```

- 唯一编译警告（基线状态）：`Core/App/Src/User_LED.c:19:14: warning: unused variable 'Key_get' [-Wunused-variable]`
- **踩过的坑**：如果在一个"沙箱/受限"环境里跑 cmake，会卡死在 `Detecting C compiler ABI info` —— 因为 ninja 需要为子进程建管道。要完整权限跑构建。

---

## 2. 发现

### F-1 I2C 无限等待（卡死主因）

`Core/App/Src/User_OLED.c` 的底层发送函数（**改前**）：

```c
void OLED_Send(uint8_t *data, uint8_t len)
{
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, data, len, HAL_MAX_DELAY);
}
```

- `HAL_MAX_DELAY` = 死等。屏掉线、上电时序不对、SDA 被干扰拉低时，HAL 会永远卡在等 `BUSY` 标志的 `while` 里。
- **不检查返回值**，失败了也没人知道。
- 现象完全对得上："按键有反应（KeyTask 优先级更高，还在跑、还在往队列塞键值），但界面彻底冻住（MenuTask 卡死，没人消费队列、没人刷屏），只能断电"。**这是最有说服力的证据。**

补充：一帧画面 = 8 页 × (3 条命令 + 1 次数据) = 32 次 `OLED_Send`，所以死等会发生在帧内任意一次传输上。

### F-2 任务栈溢出且无检查（静默型）

`Core/Src/freertos.c`（**改前**）三个线程全部：

```c
.stack_size = 128 * 4,     // 512B
```

而 `Core/Inc/FreeRTOSConfig.h`（**改前**）**没有定义** `configCHECK_FOR_STACK_OVERFLOW`（默认 0 = 不检查）。

为什么这会造成"偶发"而不是"必然"：

- 任务栈都从 `ucHeap` 里切，栈向下溢出时踩的是紧邻的 `TCB` / 下一个堆块。
- 被踩坏的东西**很可能不会被立刻用到**，于是程序能再跑几分钟，直到某个不相干的地方崩 —— 现场看起来就是"随机死机"。
- MenuTask 是最重的那个：字库线性查找（`memcmp`）、图形绘制、`HAL_I2C_Master_Transmit`，而且原来**每个 render 里还有 `snprintf`（额外 150~200B 栈）**。

**实测栈用量**（`-fstack-usage` 生成的 `.su` 文件，`-Og`）：

| 函数 | 栈帧 | 函数 | 栈帧 |
|------|------|------|------|
| `OLED_PrintString` | 64 | `HAL_I2C_Master_Transmit` | 48 |
| `OLED_SetBlock` | 56 | `HAL_SPI_Transmit` | 40 |
| `menu_render` | 40 | `OLED_ShowFrame` / `OLED_Send` | 16 |

最深链路 ≈ `menu_render(40) + 页 render(32) + OLED_PrintString(64) + OLED_SetBlock(56)` ≈ **200B**，加 FreeRTOS 上下文保存（≈80B）≈ 280B。原 512B 只剩 230B 余量 —— **某页多加几个 `char line[24]` 就会踩线**，这就是"偶发"的来源。

> ⚠ 上表是 `-Og` 的测量值。`-O0` 下栈帧会明显变大，所以**如果最终不带 `-Og`，栈要重新测一遍**（见 §5）。

### F-3 创建失败不检查

`MX_FREERTOS_Init()` 里三行创建调用，返回值全部丢弃。堆不够时 `osThreadNew` 返回 `NULL`，程序继续跑 → 少一个线程、半个界面，看起来也是"随机死机"。

### F-4 编码器计数被截断成 8 位

`Core/App/Src/User_Key.c` 的 `Key_ENC()`（**改前关键行**）：

```c
static uint8_t s_last;                        // 8 位
static int8_t  s_acc;                         // 8 位累加器
uint8_t  now   = KEY_ENC_COUNT_GET();         // TIM3 计数器是 16 位（ARR=65535），被截断
int16_t  delta = (int16_t)(now - s_last);     // 符号判断错误
```

算式：设 `s_last = 254`，真实计数走到 256（内部存为 0）。截断后 `now = 0`，`delta = (int16_t)(0 - 254) = -254`，而正确答案是 **+2**。反方向同理会算成 +254。

**现象：偶尔一下子跳过整屏菜单，越转越容易触发。**

### F-5 PWM 100% 档反而输出 0

`Core/App/Src/Menu_Motor.c` 的 `MotorPWM_SetDuty()` / `ParamPWM_SetDuty()`（**改前**）：

```c
uint64_t ccr64 = (uint64_t)(arr + 1) * duty_percent / 100;
if (ccr64 > arr + 1) ccr64 = arr + 1;                        // 上限取 arr+1
User_PWM_Motor_SetDuty((uint16_t)ccr64, (uint16_t)ccr64);    // 再转 uint16
```

ARR 可设 65535 → `arr + 1 = 65536` → `(uint16_t)65536 == 0` → **要 100% 却给了 CCR=0，输出恒低**。

关键认知：PWM 模式 1 下 `CNT < CCR` 输出高电平，而 `CNT` 最大只到 `ARR`，**所以 `CCR = ARR` 已经是 100%**，钳到 `arr+1` 从一开始就是错的。

### F-6 一个 64 位除法拖进 754B 库函数

`pwm_freq_calc()`（**改前**）：

```c
uint64_t div = (uint64_t)g_pwm_psc_div * g_pwm_arr_cnt;
return (uint32_t)(SYS_TIMER_CLOCK / div);     // 64 位除法 → 链接 __udivmoddi4 (754B)
```

M3 没有 64 位除法指令，这条语句直接把 `__udivmoddi4` 拖进 Flash。

### F-7 RAM 大户清单（基线）

`arm-none-eabi-nm --size-sort` 按大小排：

| 符号 | 大小 | 为什么这么大 | 可否处理 |
|------|------|--------------|----------|
| `ucHeap` | **4096** | FreeRTOS heap_4 总池 | ✅ RAM-2 |
| `pxReadyTasksLists` | **1120** | `configMAX_PRIORITIES(56) × 20B` 的静态链表 | ⚠ 见 §8，不能动 |
| `OLED_GRAM` | **1024** | 系统屏帧缓冲 | ❌ 必备 |
| `s_gram`（Soft_OLED） | **1024** | 第二份帧缓冲，和上一行重复 | ✅ RAM-4 |
| `Timer_Stack` | **1024** | 软件定时器服务线程 —— **工程根本没用定时器** | ✅ RAM-1 |
| `Idle_Stack` | 512 | 空闲任务（静态分配） | ❌ |
| `__sf` | **312** | newlib stdio 的 FILE 结构，只为 `snprintf` 存在 | ✅ RAM-6 / FLASH-2 |
| `ucStaticTimerQueueStorage` | 160 | 定时器命令队列 | ✅ RAM-1 |
| `sendBuffer`（OLED） | 129 | 单页发送缓冲 `OLED_COLUMN + 1` | ❌ |
| `Timer_TCB` / `Idle_TCB` | 92 / 92 | — | Timer_TCB ✅ RAM-1 |
| `hi2c1` 等 HAL 句柄 | 84 / 88 / 72×5 | — | ❌ |
| `page_stack` | 72 | 菜单页栈（6 深） | ❌ |

### F-8 FLASH 大户清单（基线）

| 符号 | 大小 | 说明 | 可否处理 |
|------|------|------|----------|
| `HAL_RCC_OscConfig` | 1284 | HAL 时钟配置，CubeMX 生成 | ❌ |
| `zh16x16` | **2952** | 82 个 16×16 汉字字模（每字 4 字节 UTF-8 头 + 32 字节点阵 = 36B） | ❌ 删字会显示方块 |
| `ascii_16x8` | **1520** | ASCII 16 号字体 | ❌ |
| `__udivmoddi4` | **754** | 64 位除法库，只为 F-6 那一行 | ✅ BUG-3 |
| `HAL_GPIO_Init` | 776 | — | ❌ |
| `HAL_I2C_Init` / `HAL_SPI_Transmit` | 648 / 648 | — | ❌ |
| `_printf_i` | **588** | newlib-nano 格式化引擎，只为 `snprintf` 打印整数 | ✅ FLASH-2 |
| `_svfprintf_r` / `_svfiprintf_r` | 496 / 496 | 同上 | ✅ FLASH-2 |
| `DC_rasData` | 512 | 测试图案（64×64 图） | ❌ 在用 |
| `HAL_I2C_Master_Transmit` | 508 | — | ❌ |
| `OLED_DrawLine` | 472 | — | ❌ |

**关键结论**：`snprintf` 这一件事同时吃掉了 Flash（约 4~5KB：`_svfprintf_r` + `_printf_i` + 相关 `_dtoa`/`_ldtoa` 路径）和 RAM（`__sf` 312B），而且每次调用还要 150~200B 栈 —— **它是"三料浪费"，必须换掉**。

另：`-O0` 本身是最大的单项浪费（`.text` 44,304B，换 `-Og` 后 27,016B），见 FLASH-1。

### F-9 干扰项（不是 bug，但容易误判）

- 根目录 `hs_err_pid6852.log`（114 KB）—— **CubeMX 的 JVM 崩溃日志**，和固件无关，可删。
- 根目录 `.idea/` —— CLion 工程文件。
- `Key.h` 里 `extern Key_type User_Key;` 只有声明没有定义，当前无人使用；将来若有人引用会**链接失败**。
- `Core/App/Inc/User_PWM.h` 等头文件里有一批 `User_PWM_*_DeInit` 函数，实际被 `--gc-sections` 丢弃或未被调用，属正常。

---

## 3. 改动清单

> **阅读方式**：每条有编号、类型、目标文件、**定位锚点**（用函数名/唯一字符串定位，因为做完新功能后行号会全变）、改前、改后、理由、收益、风险。
>
> **类型图例**：
> - 【卡死】直接消除死机/挂起
> - 【缺陷】功能上算错的 bug
> - 【RAM】【FLASH】资源优化
> - 【健壮】出问题能立刻看见，而不是静默
> - 【构建】编译/链接配置
> - 【清理】代码卫生

### 3.1 卡死类 FIX

#### FIX-1【卡死】I2C 超时 + 总线恢复

- **文件**：`Core/App/Src/User_OLED.c`
- **定位锚点**：函数 `OLED_Send()`、`OLED_ShowFrame()`；文件顶部宏定义区
- **改前**：

```c
void OLED_Send(uint8_t *data, uint8_t len)
{
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, data, len, HAL_MAX_DELAY);
}
```

- **改后**（三段）：

**① 文件顶部（宏与状态）**

```c
#define OLED_I2C_TIMEOUT_MS  20

static uint8_t s_bus_fault = 0;
```

**② 新增总线解锁函数（放在 `OLED_Send` 之前）**

```c
static void OLED_I2C_BusRecover(void)
{
  GPIO_InitTypeDef gpio = {0};
  volatile uint32_t d;

  /* 1. 先释放两条线（开漏输出 + 上拉 = 高） */
  HAL_GPIO_WritePin(OLED_SYS_SCL_GPIO_Port, OLED_SYS_SCL_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(OLED_SYS_SDA_GPIO_Port, OLED_SYS_SDA_Pin, GPIO_PIN_SET);

  gpio.Pin   = OLED_SYS_SCL_Pin | OLED_SYS_SDA_Pin;
  gpio.Mode  = GPIO_MODE_OUTPUT_OD;
  gpio.Pull  = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &gpio);

  /* 2. 打 9 个时钟（约 100kHz，够慢） */
  for (uint8_t i = 0; i < 9; i++)
  {
    HAL_GPIO_WritePin(OLED_SYS_SCL_GPIO_Port, OLED_SYS_SCL_Pin, GPIO_PIN_RESET);
    for (d = 0; d < 40; d++) { __NOP(); }
    HAL_GPIO_WritePin(OLED_SYS_SCL_GPIO_Port, OLED_SYS_SCL_Pin, GPIO_PIN_SET);
    for (d = 0; d < 40; d++) { __NOP(); }
  }

  /* 3. 补一个 STOP：SCL 高电平期间 SDA 由低变高 */
  HAL_GPIO_WritePin(OLED_SYS_SDA_GPIO_Port, OLED_SYS_SDA_Pin, GPIO_PIN_RESET);
  for (d = 0; d < 40; d++) { __NOP(); }
  HAL_GPIO_WritePin(OLED_SYS_SCL_GPIO_Port, OLED_SYS_SCL_Pin, GPIO_PIN_SET);
  for (d = 0; d < 40; d++) { __NOP(); }
  HAL_GPIO_WritePin(OLED_SYS_SDA_GPIO_Port, OLED_SYS_SDA_Pin, GPIO_PIN_SET);
  for (d = 0; d < 40; d++) { __NOP(); }
}
```

**③ `OLED_Send()` 改写**

```c
void OLED_Send(uint8_t *data, uint8_t len)
{
  if (s_bus_fault)
  {
    return;                                   /* 本轮已判定总线故障 */
  }

  if (HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, data, len, OLED_I2C_TIMEOUT_MS) != HAL_OK)
  {
    s_bus_fault = 1;
    HAL_I2C_DeInit(&hi2c1);        // 1. 复位外设状态机
    OLED_I2C_BusRecover();         // 2. GPIO 手动解锁总线
    MX_I2C1_Init();                // 3. 重新初始化（MspInit 把引脚切回 AF 开漏）
  }
}
```

**④ `OLED_ShowFrame()` 开头加一行**

```c
s_bus_fault = 0;            /* 每帧重新给总线一次机会 */
```

- **为什么这么设计**：
  1. **`s_bus_fault` 不是可选的**：一帧 32 次传输，不加标志的话每帧要等 32×20ms = 640ms，界面变成"几秒一动"，比死机更难查。加了标志，同帧后续发送直接返回，最多损失 20ms。
  2. **为什么要手动打时钟**：I2C 从机传输中途被打断可能**一直拉低 SDA**，此时外设永远等不到"总线空闲"，**光调 `HAL_I2C_Init` 救不回来**（这是 I2C 的标准坑）。恢复流程必须是：外设复位 → 临时切成开漏 GPIO → 打 9 个时钟让从机把当前字节走完 → 补 STOP → `MX_I2C1_Init()` 把引脚切回 AF 开漏。
  3. **每帧清零**：故障恢复后界面自动继续，不需要用户断电。
- **收益**：消除"界面冻死"这一整类现象。
- **风险/依赖**：
  - 引脚宏 `OLED_SYS_SCL_Pin`(PB8) / `OLED_SYS_SDA_Pin`(PB9) 来自 `Core/Inc/main.h`，**若以后改 I2C 引脚，这里要同步**。
  - `HAL_I2C_Init` 要求 GPIO 已是 AF 开漏 —— `MX_I2C1_Init()` 内部的 `HAL_I2C_MspInit` 会重新配置，所以第三步不能省。
  - 20ms 超时是按当前 **400kHz** 算的（一页 129 字节 ≈ 2.9ms，余量 7 倍）。**若以后把 I2C 降到 100kHz，一页 ≈ 11.6ms，仍够；但若要一次发更大块，需放大超时**。
- **验证**：运行时拔屏/短接 SDA，界面应只卡一帧（~20ms）并自行恢复；恢复后屏幕重新正常刷。

#### FIX-2【卡死】任务栈重排

- **文件**：`Core/Src/freertos.c`
- **定位锚点**：`KeyTask_attributes` / `MenuTask_attributes` 定义；`.stack_size = 128 * 4`
- **改前**：三个线程（KeyTask / UserLEDTask / MenuTask）全部 `.stack_size = 128 * 4`（512B）
- **改后**：

```c
const osThreadAttr_t KeyTask_attributes = {
  .name = "KeyTask",
  /* 只用 256B：这个线程只做 GPIO 采样 + 往队列塞 1 字节。 */
  .stack_size = 256,
  .priority = (osPriority_t) osPriorityHigh,
};

const osThreadAttr_t MenuTask_attributes = {
  .name = "MenuTask",
  /* 1024B：界面线程要跑字库查找 + 图形绘制 + HAL I2C 传输。 */
  .stack_size = 1024,
  .priority = (osPriority_t) osPriorityLow,
};
```

- **为什么**：KeyTask 实测栈帧只有十几字节，512B 是浪费；MenuTask 实测链路约 200B（`-Og`）+ 上下文 ≈280B，512B 余量太薄，1024B 给 ~5 倍余量。
- **收益**：主要价值是"不再溢出"，RAM 净变化 +256B（一个减一个加）。真正省 RAM 的是 FIX-2 配套的堆缩减（RAM-2）。
- **风险**：**优先级必须继续写成 `osPriorityXXX` 枚举值**。因为 CMSIS-RTOS2 的 `osThreadNew`（`cmsis_os2.c`）**直接把 `osPriority_t` 枚举值当 FreeRTOS 优先级编号用**，没有偏移换算；写裸数字（如 4）虽然也能跑，但可读性差且易与 `configMAX_PRIORITIES` 校验冲突。
- **验证**：见 §6 人工清单 + 栈溢出钩子不再触发。

#### FIX-3【卡死】创建失败检查

- **文件**：`Core/Src/freertos.c`，函数 `MX_FREERTOS_Init()`
- **定位锚点**：`KeyQueueHandle = osMessageQueueNew(...)` 之后的三个 `osThreadNew` 调用
- **改前**：三个返回值全部不检查
- **改后**（放在 `MX_FREERTOS_Init()` 末尾）：

```c
if ((KeyQueueHandle == NULL) || (KeyTaskHandle == NULL) || (MenuTaskHandle == NULL))
{
  App_FatalBlink();
}
```

- **为什么**：资源没创建成功时继续跑，等于带着半个系统启动，现场表现和"随机死机"无法区分。宁可**明确停机**。
- **配套**：`App_FatalBlink()` 见 ROB-2。

### 3.2 缺陷类 BUG

#### BUG-1【缺陷】编码器按 16 位模差取增量

- **文件**：`Core/App/Src/User_Key.c`，函数 `Key_ENC()`
- **定位锚点**：`static uint8_t s_last`、`KEY_ENC_COUNT_GET()`、`s_acc`
- **改后**（核心逻辑）：

```c
static void Key_ENC(void)
{
    static uint16_t s_last   = 0;
    static int32_t  s_acc    = 0;      /* 累计未满一步的计数，32 位不会溢出 */
    static uint8_t  s_inited = 0;

    Key_type keyState = KeyNone;
    uint16_t now      = (uint16_t)KEY_ENC_COUNT_GET();

    if (!s_inited) {
        s_last   = now;
        s_acc    = 0;
        s_inited = 1;
        return;
    }

    int16_t delta = (int16_t)(uint16_t)(now - s_last);   /* 无符号模差，回绕自动正确 */
    s_last  = now;
    s_acc  += delta;

    while (s_acc >= 4) { s_acc -= 4; keyState = Key_ENC_PLUS; }
    while (s_acc <= -4) { s_acc += 4; keyState = Key_ENC_MINUS; }

    if (keyState != KeyNone) { /* osMessageQueuePut(...) */ }
}
```

- **为什么**：
  - `(uint16_t)(now - s_last)` 是环形计数器取增量的标准写法：`(uint16_t)(0 - 65534) = 2`，转 `int16_t` 得 **+2**，天然处理 0/65535 回绕。
  - `s_inited` 是新增的：上电时 TIM3 计数器可能是任意值，第一次采样只取基准，**避免开机瞬间跳一大段**。
  - `s_acc` 用 `int32_t`：`int8_t` 累加几十个计数就溢出。
- **收益**：消除"偶尔狂跳菜单"。
- **风险**：四分之一分频阈值 `4` 取决于 EC11 每格计数；若换编码器需重调。

#### BUG-2【缺陷】PWM 占空比换算（CCR 钳到 ARR，32 位）

- **文件**：`Core/App/Src/Menu_Motor.c`
- **定位锚点**：`MotorPWM_SetDuty()`、`ParamPWM_SetDuty()`
- **改后**（新增辅助函数 + 两个调用点改为调它）：

```c
static uint32_t pwm_duty_to_ccr(uint32_t arr, uint32_t duty_percent)
{
    uint32_t ccr = ((arr + 1u) * duty_percent) / 100u;
    if (ccr > arr)
    {
        ccr = arr;                     /* 上限取 arr，不取 arr+1 */
    }
    return ccr;
}

static void MotorPWM_SetDuty(uint8_t duty_percent)
{
    uint32_t ccr = pwm_duty_to_ccr(MotorPWM_GetAutoReload(), duty_percent);
    User_PWM_Motor_SetDuty(ccr, ccr);      /* 直接传 uint32_t，不再强转 uint16_t */
}
```

- **为什么**：见 F-5。32 位足够（`65536 × 100 < 2^32`），不需要 64 位。
- **注意**：`User_PWM_Motor_SetDuty(uint32_t, uint32_t)` 内部还会再钳一次到 `arr`，这里是双保险。
- **验证**：占空比拉到 100%，用示波器看应输出恒高（CCR=ARR）。

#### BUG-3【缺陷】`pwm_freq_calc()` 去掉 64 位除法

- **文件**：`Core/App/Src/Menu_Motor.c`，函数 `pwm_freq_calc()`
- **改后**：

```c
if (g_pwm_psc_div == 0u || g_pwm_arr_cnt == 0u) return 0u;

/* 先用 64 位判溢出（只有比较、没有除法），确认能装进 32 位再做 32 位除法 */
if ((uint64_t)g_pwm_psc_div * (uint64_t)g_pwm_arr_cnt > (uint64_t)SYS_TIMER_CLOCK)
{
    return 0u;                      /* 频率不足 1Hz，显示 0 */
}

return SYS_TIMER_CLOCK / (g_pwm_psc_div * g_pwm_arr_cnt);
```

- **为什么**：只在比较时用 64 位，避免 `__udivmoddi4`。
- **坑（重要）**：边界必须用 `>` 而不是 `>=`。`psc × arr` 正好等于 72,000,000 时频率是 **1Hz**，应该照常显示 1。用 `>=` 会显示 0。
- **收益**：Flash −754B。

### 3.3 RAM 类

#### RAM-1【RAM】关闭软件定时器内核（−1,356B）

- **文件**：`Core/Inc/FreeRTOSConfig.h`
- **定位锚点**：`configUSE_TIMERS`
- **改后**（**四个宏必须同时改，否则编译不过**）：

```c
#define configUSE_TIMERS                         0
#define configUSE_OS2_TIMER                      0
#define configUSE_OS2_EVENTFLAGS_FROM_ISR        0
#define INCLUDE_xTimerPendFunctionCall           0
```

- **为什么**：工程里没有任何 `osTimerNew` / `xTimerCreate`，但 `configUSE_TIMERS = 1` 时内核仍会**静态创建**定时器服务线程：`Timer_Stack` 1024 + `Timer_TCB` 92 + 命令队列 240 ≈ **1.35KB**，纯浪费。
- **为什么必须四个一起改**（踩过的坑）：
  - `configUSE_TIMERS 0` 时 `timers.c` 会 `#error` 要求 `INCLUDE_xTimerPendFunctionCall == 1`；
  - `cmsis_os2.c` 的 `osTimer*` 和 `osEventFlags*FromISR` 需要 `configUSE_OS2_TIMER` / `configUSE_OS2_EVENTFLAGS_FROM_ISR` 打开，否则走 `#error` 分支。
- **风险（要看 §5）**：以后**不能用 `osTimerNew()`**、**不能在中断里调 `osEventFlagsSet/Clear()`**。要用就把这四个宏一起改回 1。

#### RAM-2【RAM】堆 4096 → 2560（−1,536B）

- **文件**：`Core/Inc/FreeRTOSConfig.h`
- **改后**：`#define configTOTAL_HEAP_SIZE  ((size_t)2560)`
- **为什么**：算过账才知道 4KB 有一半空转：

| 堆内开销 | 大小 |
|----------|------|
| MenuTask 栈 + TCB | 1024 + 92 |
| KeyTask 栈 + TCB | 256 + 92 |
| KeyQueue（结构 + 8 字节存储） | ≈ 128 |
| heap_4 分块头/对齐 | ≈ 48 |
| **合计 / 余量** | **≈ 1640 / 920** |

- 已确认 `cmsis_os2.c` 里 `pvPortMalloc` 只出现在 4 处（`uxTaskGetSystemState`、定时器回调、内存池 ×2），**`osThreadNew` 本身不从堆额外分配**，所以 2560 够了。
- **风险**：**这条和 FIX-2 / RAM-3 是耦合的** —— 栈尺寸变了、任务数变了，这账就要重算。新增任务前必须重算，否则会走 `vApplicationMallocFailedHook()` 快闪。

#### RAM-3【RAM】删除空转的 `UserLEDTask`

- **文件**：`Core/Src/freertos.c`
- **改法**：删除 `UserLEDTask_attributes` 定义、`UserLEDTaskHandle`、`osThreadNew(StartUserLEDTask, ...)` 调用、以及文件末尾的 `__weak void StartUserLEDTask(...)` 桩（**保留 `Core/App/Src/User_LED.c` 里的真实实现**，将来要做按键点灯时按 README 第 6 节重新建线程）。
- **为什么**：它的函数体只有 `for(;;) osDelay(1);`，点灯逻辑全被注释。512B 栈 + 92B TCB + 堆开销 ≈ 650B，换一个空转线程不值。
- **收益**：本身不减 `.bss`（`ucHeap` 是固定大小），但**正是它让 RAM-2 的 2560 成立**。两项合起来 `.bss` 实际只减 1,536B。

#### RAM-4【RAM】两套 OLED 驱动共用一块显存（−1,024B）

- **文件**：`Core/App/Src/Soft_OLED.c`
- **定位锚点**：`static uint8_t s_gram[8][128];`
- **改后**：

```c
/* 显存：最大 128×64，与 OLED.c 的 OLED_GRAM 复用同一块内存 */
extern uint8_t OLED_GRAM[8][128];
#define s_gram OLED_GRAM
```

- **为什么**：`OLED.c` 有 `OLED_GRAM[8][128]`，`Soft_OLED.c` 又有一个 `s_gram[8][128]`，各 1KB。用 `#define` 别名，**原文件里 4 处 `s_gram` 用法一个字都不用改**。
- **安全性依据**：本工程刷新流程永远是"清空 → 画 → 立刻推屏"，三个测试页（`i2c_test_page` / `spi_test_page` / `oled_info_page`）**都在同一个 MenuTask 里串行执行**，两套驱动不可能同时持有有效画面。
- **⚠ 强约束（见 §5）**：**一旦要做"双屏同时显示"或"双缓冲"，必须把这两行改回独立的 `static uint8_t s_gram[8][128]`。**

#### RAM-5【RAM】链接脚本主堆/主栈收紧（−512B）

- **文件**：`STM32F103XX_FLASH.ld`
- **改后**：

```ld
_Min_Heap_Size = 0x100;      /* 256B：整个工程没有 malloc/free 使用者 */
_Min_Stack_Size = 0x300;     /* 768B：MSP 只在启动与中断里用 */
```

- **为什么**：`._user_heap_stack` 段从 1540B 降到 1024B。这块是链接脚本的"保底预留"，不是真实需求 —— 工程没有 `malloc` 使用者，MSP 也只在复位/中断里用（任务都在 PSP 上跑，栈在 `ucHeap` 里）。
- **风险**：若以后在中断里调用很深的函数链、或引入 `printf`（newlib 会 malloc）、或加大块局部数组给中断处理，主栈要重新评估。**`_Min_Stack_Size` 别低于 0x300。**

#### RAM-6【RAM】去掉 `snprintf` → `__sf` 消失（−312B）

- **实现**：见 FLASH-2（同一处改动）。
- **为什么**：newlib-nano 的 `snprintf` 会链接进 stdio 的 `FILE` 结构 `__sf`（312B RAM）。三处 UI 代码不再调用它，`__sf` 从 `.bss` 消失。

### 3.4 FLASH 类

#### FLASH-1【FLASH】Debug 优化等级 `-O0` → `-Og`（≈ −13,300B，**性价比最高的一条**）

- **文件**：`cmake/gcc-arm-none-eabi.cmake`
- **定位锚点**：`CMAKE_C_FLAGS_DEBUG`
- **改后**：

```cmake
set(CMAKE_C_FLAGS_DEBUG "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE "-Os -g0")
```

- **为什么**：`-O0` 把每个中间值都写回栈、每个表达式都重新从内存读，代码量巨大。`-Og` 是 GCC 专为调试设计的优化等级：**保留完整 `-g3` 调试信息，gdb 单步/看变量完全正常**，但会做寄存器分配和部分内联。
- **实测**：`.text` 从 44,304 → 27,016（源码改动后对比：46,760 → 33,736）。**Debug 构建的 Flash 直接砍掉 13.3KB。**
- **风险 / 见 §5**：`-Og` 下栈帧比 `-O0` **小**。也就是说 **FIX-2 的栈尺寸结论是在 `-Og` 下测的** —— 如果最终决定不启用 `-Og`，必须用 `-O0` 重测 `.su`。
- **回退方法**：改回 `-O0 -g3`，Flash 多占约 13KB（还有余量）。

#### FLASH-2【FLASH】新增 `Ui_Text` 替代 `snprintf`（≈ −4,300B）

- **新增文件**：`Core/App/Inc/Ui_Text.h`、`Core/App/Src/Ui_Text.c`（见 BUILD-1，别忘加进 `CMakeLists.txt`）
- **改动文件**：`Core/App/Src/Menu_Motor.c`、`Menu_Servo.c`、`Menu_OLED.c`
- **改法**：
  1. 三个文件里 `#include <stdio.h>` 换成 `#include "Ui_Text.h"`
  2. 12 处 `snprintf` 全部改成链式写法
  3. 行缓冲区 `char line[24]` 统一放大到 `char line[32]`

- **`Ui_Text.h`（完整接口）**：

```c
char *Ui_PutStr(char *p, const char *s);      /* 追加字符串 */
char *Ui_PutChar(char *p, char c);            /* 追加单字符 */
char *Ui_PutU32(char *p, uint32_t v);         /* 追加 uint32 十进制，0 输出 "0" */
char *Ui_PutFixed2(char *p, uint32_t v100);   /* 两位小数：750 → "7.50" */
```

- **`Ui_Text.c`（完整实现，47 行）**：

```c
#include "Ui_Text.h"

/* 除 10 / 模 10 都是常量除，编译期展开成乘法，不会引入 __aeabi_uidiv */

char *Ui_PutStr(char *p, const char *s)
{
    while (*s != '\0') { *p++ = *s++; }
    return p;
}

char *Ui_PutChar(char *p, char c)
{
    *p++ = c;
    return p;
}

char *Ui_PutU32(char *p, uint32_t v)
{
    char    tmp[10];            /* uint32 最多 10 位 */
    uint8_t n = 0;

    do {
        tmp[n++] = (char)('0' + (char)(v % 10u));
        v /= 10u;
    } while (v != 0u);

    while (n != 0u) { *p++ = tmp[--n]; }
    return p;
}

char *Ui_PutFixed2(char *p, uint32_t v100)
{
    uint32_t frac = v100 % 100u;

    p    = Ui_PutU32(p, v100 / 100u);
    *p++ = '.';
    *p++ = (char)('0' + (char)(frac / 10u));
    *p++ = (char)('0' + (char)(frac % 10u));
    return p;
}
```

- **用法对照**：

```c
/* 改前 */
char line[24];
snprintf(line, sizeof(line), "占空比:%u.%02u%%", s_duty_bp / 100, s_duty_bp % 100);

/* 改后 */
char line[32];
char *p = Ui_PutStr(line, "占空比:");
p = Ui_PutFixed2(p, s_duty_bp);
p = Ui_PutChar(p, '%');
*p = '\0';
```

- **为什么**：`snprintf` 在这里只用来打印整数，却要拖进整套格式化引擎（`_svfprintf_r` / `_printf_i` / `_svfiprintf_r`），**同时吃 Flash（4~5KB）、RAM（`__sf` 312B）和栈（每次 150~200B）**。
- **附带好处**：链式写法没有格式串，**杜绝 `%u` / `%lu` 与 `uint32_t` 类型不匹配**的隐患（原来 `"频率:%luHz"` 传给的是 `uint32_t`，在 ILP32 上侥幸正确）。
- **限制**：**没有边界检查**，缓冲区要自己留够。中文一个字 3 字节 UTF-8，一行 128px 最多 8 个汉字 ≈ 24B，所以 `line[32]` 够。
- **⚠ 见 §5**：如果新功能要打印**浮点、十六进制、负数、左对齐补零**，别直接退回 `snprintf`（一退回去 Flash 立刻涨回 4~5KB）。应该扩展 `Ui_Text`（加 `Ui_PutHex`、`Ui_PutInt32` 之类）。

#### FLASH-3【FLASH】定时器内核代码不再编译（≈ −500B）

- RAM-1 的副产物，`timers.c` 主体不参与编译。无需单独操作。

### 3.5 健壮性类 ROB

#### ROB-1【健壮】开启栈溢出与堆失败检查

- **文件**：`Core/Inc/FreeRTOSConfig.h`
- **改后**（原来这两个宏**根本不存在**）：

```c
#define configCHECK_FOR_STACK_OVERFLOW  2      /* 0=不检查(默认,也就是原来的"静默踩内存") */
#define configUSE_MALLOC_FAILED_HOOK    1
```

- **为什么**：栈溢出最可怕的地方是"静默"——踩坏的是紧邻的 TCB/堆块，几分钟后才随机崩。开启 method 2（每次任务切换检查栈末尾填充图案）后，溢出会**当场**调用钩子。

#### ROB-2【健壮】致命停机指示 + 两个钩子

- **文件**：`Core/Src/freertos.c`
- **改法**：在 `USER CODE BEGIN FunctionPrototypes` 里声明 `static void App_FatalBlink(void);`，在 `USER CODE BEGIN Application` 里实现：

```c
static void App_FatalBlink(void)
{
  for (;;)
  {
    HAL_GPIO_TogglePin(User_LED_GPIO_Port, User_LED_Pin);   /* PC13 */
    for (volatile uint32_t i = 0; i < 300000u; i++) { __NOP(); }
  }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
  (void)xTask; (void)pcTaskName;
  App_FatalBlink();
}

void vApplicationMallocFailedHook(void)
{
  App_FatalBlink();
}
```

- **为什么用忙等而不是 `osDelay`/`HAL_Delay`**：可能出问题的时机（堆耗尽、调度器启动过程中）**不一定能安全调用 RTOS 接口**。
- **收益**：把"随机死机"变成"PC13 快闪 + 在钩子下断点看 `pcTaskName` 就知道是哪个线程"。
- **风险**：`vApplicationMallocFailedHook` 里直接停机，意味着**任何一次临时的堆分配失败都会导致死机**。如果将来引入内存池/动态申请，要改成"重试 + 计数"而不是立刻停机。

### 3.6 构建类 BUILD

#### BUILD-1【构建】`CMakeLists.txt` 加新文件

- **文件**：`CMakeLists.txt`
- **定位锚点**：`add_executable(Comprehensive_test_System ...)` 的显式文件列表
- **改法**：在末尾（`Menu_Servo.c` 之后）追加：

```cmake
    Core/App/Inc/Ui_Text.h
    Core/App/Src/Ui_Text.c
```

- **为什么**：本工程的 `CMakeLists.txt` **显式列出每个源文件**（不是 `GLOB`），新增 `.c` 不加进去就是"未定义符号"链接错误。

### 3.7 清理类 CLEAN

#### CLEAN-1【清理】删除未使用变量

- **文件**：`Core/App/Src/User_LED.c`
- **改法**：删掉 `StartUserLEDTask()` 里未使用的 `Key_type Key_get = KeyNone;`（唯一的编译警告来源）。
- **注意**：这个文件如果不再被 `freertos.c` 引用（RAM-3），`StartUserLEDTask` 本身就是死代码，会被 `--gc-sections` 丢掉 —— 但**函数体留着**，将来恢复点灯用。

#### CLEAN-2【缺陷预防】舵机占空比换算改 32 位

- **文件**：`Core/App/Src/User_PWM.c`，函数 `User_PWM_Servo_SetDuty`
- **改后**：

```c
uint32_t period = arr + 1;                      /* ARR=19999 → 20000 */
uint32_t min = (period * 25u) / 1000u;          /* 2.5%  → 500  = 0.5ms */
uint32_t max = (period * 125u) / 1000u;         /* 12.5% → 2500 = 2.5ms */
```

- **为什么**：原来用 `(uint64_t)period * 25 / 1000`，虽不会溢出但会链接 64 位除法库。`period ≤ 20000`，`×125` 才 2.5e6，**32 位足够**。
- 同类改动：`Core/App/Src/Menu_Servo.c` 的 `servo_apply()`：

```c
uint32_t ccr = (period * (uint32_t)s_duty_bp) / 10000u;   /* period ≤ 20000、duty_bp ≤ 1250 */
```

---

## 4. 应用顺序与依赖

按风险和依赖排成 5 批，**每批做完编译一次**：

| 批次 | 条目 | 说明 |
|------|------|------|
| **批 1｜零风险清理** | CLEAN-1、FLASH-3（自动） | 先让编译零警告 |
| **批 2｜构建配置** | BUILD-1、FLASH-1（`-Og`） | 先把 `Ui_Text.c` 挂进工程；`-Og` 单独一步便于对照组 |
| **批 3｜修卡死（核心）** | FIX-1、FIX-2、FIX-3 + ROB-1、ROB-2 | **必须同批**：FIX-3 依赖 ROB-2 的 `App_FatalBlink`，ROB-1 依赖 FIX-2 的钩子实现 |
| **批 4｜修缺陷** | BUG-1、BUG-2、BUG-3、CLEAN-2 | 互相独立，可与批 3 交换 |
| **批 5｜降资源** | FLASH-2（+RAM-6）、RAM-1、RAM-2、RAM-3、RAM-4、RAM-5 | RAM-2 依赖 RAM-3；RAM-1 必须四个宏同改 |

依赖关系（箭头 = 必须先做左边）：

```
ROB-2 (App_FatalBlink) ──► FIX-3
FIX-2 (栈尺寸)  ┐
RAM-3 (删任务)  ├──► RAM-2 (算堆账)
                ┘
BUILD-1 (加文件) ──► FLASH-2 (Ui_Text)
FLASH-2 ──► RAM-6 (__sf 消失)
RAM-1 (四宏同改，内部自洽)
```

---

## 5. 冲突预警（新功能 vs 本条优化）

**这一节是本文档最重要的部分**。功能做完后再套用这些优化，最容易出问题的不是"改错"，而是"优化和新增功能互相打架"。逐条对照：

| 优化条目 | 会被什么新功能打破 | 症状 | 对策 |
|----------|---------------------|------|------|
| **RAM-1** 关定时器 | 用 `osTimerNew()` 做软件定时；在中断里 `osEventFlagsSet/Clear` | **编译报 `#error`**（好查） | 四个宏一起改回 1，接受 +1.35KB |
| **RAM-2** 堆 2560 | 新增任务；队列变深/元素变大 | `vApplicationMallocFailedHook()` → PC13 快闪 | 按 `栈 + 92 + 48` / 队列 `80 + 深度×元素` 重算 |
| **RAM-3** 删 UserLEDTask | 想做按键点灯/心跳灯 | 灯不亮（无线程调用） | 按 README §6 重建线程，或直接在别的任务里调 `User_LED_Toggle()` |
| **RAM-4** 共用显存 | **双屏同时显示**；双缓冲（一个显示、一个绘制）；想在测试页保留一帧画面 | 花屏/闪屏/画面被另一半覆盖 | **必须改回独立 `static uint8_t s_gram[8][128]`**（+1KB） |
| **RAM-5** 链接脚本 0x100/0x300 | 中断里调深函数链；重新引入 `printf`（newlib 会 malloc）；中断处理里放大数组 | 主栈溢出 → HardFault（MSP 溢出没有钩子可抓，表现为死循环或复位） | `_Min_Stack_Size` 回到 0x400；有 malloc 就回到 0x200 |
| **RAM-6 / FLASH-2** 去 printf | 新功能要打印**浮点 / 十六进制 / 负数 / 补零对齐** | 想顺手加个 `snprintf`，Flash 立刻 +4~5KB | **扩展 `Ui_Text`**（`Ui_PutHex` / `Ui_PutInt32` / `Ui_PutFixedN`），别退回 `snprintf` |
| **FIX-1** I2C 20ms 超时 | I2C 降到 100kHz 且一次发更大块；新增第二个 I2C 从机（同总线共用恢复逻辑） | 偶发超时失败、误判"总线故障" | 放大 `OLED_I2C_TIMEOUT_MS`；若 I2C 引脚改了，`OLED_I2C_BusRecover()` 里的引脚宏要同步 |
| **FIX-2** 栈尺寸 | 新增的页面在栈上放了**大局部数组**（图表缓冲、字符串拼接）；新增任务用默认 512B | 栈溢出钩子触发 / 静默踩内存 | 每加一页就重看 `.su`：`-fstack-usage` 生成的 `.su` 里看该页 render 的栈帧 |
| **FLASH-1** `-Og` | —— | 反汇编与源码行对应变差（但 gdb 单步仍正常） | 需要严格对应时临时改回 `-O0` |
| **ROB-2** malloc 钩子停机 | 引入内存池 / 运行期动态分配 | 一次分配失败就死机 | 钩子改成"记录 + 重试"，别立刻停机 |
| **BUG-1** 编码器 1/4 分频 | 换编码器型号（每格计数不同） | 转一格跳多行/不动 | 调阈值 `4` |

**另外两条"优化前就该知道"的规律**（新功能容易犯）：

1. **`FuncPage.refresh_ms` 决定 MenuTask 的唤醒频率**。设成 10ms 的页面会让 I2C 刷新吃掉大部分 CPU（一帧 400kHz 下约 25ms）。定时刷新类页面（如运行时间）建议 ≥ 200ms。
2. **`on_back` 返回 `true` = "已消费 Key2，不要退栈"**。这是编辑态回滚的标准写法（`Menu_Servo.c` 是范例），新写的编辑页照抄，否则会出现"按返回直接跳两级"。

---

## 6. 验证关卡

### 6.1 两个必须对上的数字

应用完改动后，重新配置 + 全新编译（**别用增量构建**，`CMakeCache` 会残留旧优化等级）：

```bash
cmake -S <项目根> -B <新目录> -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=<项目根>/cmake/gcc-arm-none-eabi.cmake \
      -DCMAKE_BUILD_TYPE=Debug
cmake --build <新目录>
```

| 关卡 | 条件 | RAM | FLASH |
|------|------|-----|-------|
| **A｜源码改动 + `-O0`** | 只应用源码改动，`CMAKE_C_FLAGS_DEBUG` 仍是 `-O0 -g3` | **7,496 B（36.60%）** | **46,760 B（71.35%）** |
| **B｜源码改动 + `-Og`** | 再应用 FLASH-1 | **7,472 B（36.48%）** | **33,736 B（51.48%）** |
| 基线（对照） | 什么都没改 | 12,392 B（60.51%） | 51,336 B（78.33%） |

关卡 B 的分段（`size -A`）：

| 段 | 基线 | 关卡 B |
|----|------|--------|
| `.isr_vector` | 268 | 268 |
| `.text` | 44,304 | **27,016** |
| `.rodata` | 6,600 | **6,396** |
| `.data` | 144 | **44** |
| `.bss` | 10,708 | **6,404** |
| `._user_heap_stack` | 1,540 | **1,024** |

> **判定方法**：数字对不上时先看是哪一段超了 —— `.text` 超说明有函数没被优化掉（大概率是新功能的代码）；`.bss` 超说明静态变量多了（大概率是显存/缓冲）；`._user_heap_stack` 超说明链接脚本没改。

### 6.2 收益归因（便于判断"这条到底省了多少"）

RAM：12,392 → 7,472（**−4,920 B**）

| 措施 | 省下 | 性质 |
|------|------|------|
| RAM-1 关软件定时器 | 1,356 | 实测（`Timer_Stack 1024` + `Timer_TCB 92` + 队列 240） |
| RAM-2 堆 4096→2560 | 1,536 | 实测（`ucHeap` 符号变化） |
| RAM-4 共用显存 | 1,024 | 实测（`s_gram` 符号消失） |
| RAM-5 链接脚本 | 512 | 实测（`._user_heap_stack` 1540→1024） |
| RAM-6 去 printf | 312 | 实测（`__sf` 符号消失） |
| FIX-2 栈重排 | −256 / +512 | 净 +256（KeyTask 缩、MenuTask 涨） |

> 逐项相加约 −5,136，与实测 −4,920 的差额来自结构体对齐与新增小变量（`s_bus_fault` 等）。**以实测为准，别拿分项硬凑。**

FLASH：51,336 → 33,736（**−17,600 B**）

| 措施 | 省下 | 性质 |
|------|------|------|
| FLASH-1 `-O0`→`-Og` | ≈ 13,268 | 实测（46,760 → 33,736） |
| FLASH-2 去 printf | ≈ 4,300 | 估算（`_svfprintf_r`/`_printf_i` 等符号消失） |
| BUG-3 去 `__udivmoddi4` | 754 | 实测（符号消失） |
| FLASH-3 定时器代码 | ≈ 500 | 估算 |

> 后三项**不能再与 13,268 相加**：它们包含在"源码改动让 Flash 从 51,336 降到 46,760（−4,576B）"里。

### 6.3 人工功能清单（编译通过 ≠ 功能正确）

上板后逐项过：

- [ ] 开机 → OLED 正常显示主菜单，光标在第 1 项
- [ ] 编码器正转/反转 → 光标逐项移动，**不跳项**（BUG-1）
- [ ] 编码器快速连转十几圈 → 光标最多到列表末尾循环，**不暴走**
- [ ] Key1 进入子菜单 / Key2 返回上级，**不会一下退两级**（`on_back` 语义）
- [ ] PWM 页：频率改动→占空比保持不变；占空比 0/50/**100** 三档输出正确（BUG-2，示波器看 100% 是恒高）
- [ ] 频率显示：分频=72、计数=1000 → 显示 1000Hz；**分频=72、计数=72000（若有）边界不显示 0 除非真 <1Hz**（BUG-3 的 `>` 边界）
- [ ] 舵机页：占空比 7.50% → 高电平 1.50ms，2.5%~12.5% 两端能被钳住
- [ ] OLED 测试页：I2C 测试 5 种型号都能初始化；SPI 测试能出图
- [ ] OLED 信息页：运行秒数在涨（验证 `osKernelGetTickCount` 与 `refresh_ms`）
- [ ] **拔屏/短接 SDA 再松手**：界面卡一帧后自行恢复（FIX-1，最重要的一项）
- [ ] 连续运行 30 分钟以上，**PC13 不出现快闪**（快闪 = 栈溢出或堆耗尽触发钩子）

---

## 7. 关于回退

⚠ **动手前请确认你有可靠的还原途径**。我在 2026-02 检查过项目目录：

```
.idea / build / cmake / Core / Drivers / Middlewares
```

**没有 `.git`，也没有任何 `.orig` / `.bak` 备份**。也就是说"回退"不能靠版本控制完成。

三个可行途径（任选）：

1. **OneDrive 版本历史**（最省事）：项目在 `OneDrive\Desktop\` 下，右键项目文件夹 → "版本历史"，选改动之前的版本还原。注意 OneDrive 的历史保留期有限，**别拖太久**。
2. **手动逐条还原**：本文档 §3 每条的"改前"描述足够定位（本次改动都是小 hunk，没有大段重写）。
3. **让我生成回退清单/补丁**：如果你现在告诉我"没有备份"，我可以基于本文档逐文件写出"把 A 改回 B"的精确清单（甚至反向 patch）。

**回退时会一并撤销的东西**：

- `README.md` 中新增的 §11A 优化记录，以及 §6/§9.4/§10/§11/§13/§14 的修订（README 会回到"优化前"版本，那里记录的资源数字是 60.51% / 78.33%）。
- 本文档 `OPTIMIZE_MEMO.md` **是新增文件，不属于原工程，回退时请保留**（它就是为回退后重新应用而写的）。
- 新增的 `Core/App/Inc/Ui_Text.h`、`Core/App/Src/Ui_Text.c` 属于本次改动，回退时一并删除（否则 `CMakeLists.txt` 里的引用也要跟着删）。

---

## 8. 当时评估过但没做的事

留着备查，避免以后重复论证：

| 想法 | 可省 | 为什么没做 |
|------|------|-----------|
| `configMAX_PRIORITIES` 56 → 8 | RAM −960B | `freertos_os2.h:293` 有 `#if (configMAX_PRIORITIES != 56) #error` **硬检查**，改小必须同时改 ST 中间件头文件，CubeMX 升级固件包时会被覆盖。收益不值这个维护风险。**若哪天真要做**：改 `freertos_os2.h` 的检查 + 把三个任务的 `.priority` 改成 0~7 裸值（`osPriorityHigh` 枚举值 40 会越界写 `pxReadyTasksLists`，直接崩）。 |
| 裁剪 `zh16x16` 字库 | FLASH −(2,952 − 保留字数×36) | 82 个汉字是界面实际在用的，删字会显示方块。 |
| 换 picolibc 工具链 | 未知 | 工程里已有 `cmake/starm-clang.cmake`（`STARM_PICOLIBC`）可作备选，但需自己维护，收益不稳定。 |
| OLED 刷屏改 DMA | CPU 占用 | 会显著增加代码复杂度与 RAM（DMA 缓冲）；目前 25ms/帧在 MenuTask 里可接受。 |
| 双缓冲（画一帧推一帧） | 无（+1KB） | RAM 当时紧张；**功能做完后若 RAM 宽裕，这是消除闪屏的好办法**（注意与 RAM-4 冲突）。 |
| 把 `OLED.c` 也改成走 `OLED_Bus` 抽象 | 代码统一 | 改动面大，收益只是"好看"。 |

---

## 9. 遗留问题与待确认

1. **回退途径**：你有备份吗？（§7）若没有，先别回退，让我出清单。
2. **`-Og` 要不要一起应用**：功能开发期建议先留 `-O0`（调试更直观、栈更大更安全），把 FLASH-1 放到功能全部做完后的最后一步。若你这么选，**FIX-2 的栈尺寸要在 `-O0` 下重新用 `.su` 核一遍**。
3. **那四个空菜单项（步进/串口/超声波/红外）的实现顺序**会影响资源账：超声波要定时器（可能需要 `osTimer` 或 TIM 输入捕获）、串口要收数据（可能要环形缓冲 + 中断）、红外要 ADC/比较器。**建议每做完一项就跑一次 §6.1 的关卡，别攒到最后一起算。**
4. **`Key.h` 里的悬空声明** `extern Key_type User_Key;`（只有声明没有定义）：要么删掉，要么补定义。现在没人用，但哪天有人引用就是链接错误。
5. **根目录 `hs_err_pid6852.log`**（114KB，CubeMX 的 JVM 崩溃日志）可删，并建议把 `hs_err_pid*.log`、`build/`、`.idea/` 加进 `.gitignore`（如果之后建 git 仓库的话）。
6. **没有 git 这件事本身**：功能做完后再做一轮优化、还可能要反复试，强烈建议先 `git init` 打一个基线提交，否则每次都要靠 OneDrive 历史。

---

## 附：本次改动文件汇总（回退/重做时的核对清单）

| 文件 | 类型 | 涉及条目 |
|------|------|----------|
| `Core/Src/freertos.c` | 改 | FIX-2、FIX-3、RAM-3、ROB-2 |
| `Core/Inc/FreeRTOSConfig.h` | 改 | RAM-1、RAM-2、ROB-1 |
| `Core/App/Src/User_OLED.c` | 改 | FIX-1 |
| `Core/App/Src/Soft_OLED.c` | 改 | RAM-4 |
| `Core/App/Src/User_Key.c` | 改 | BUG-1 |
| `Core/App/Src/Menu_Motor.c` | 改 | BUG-2、BUG-3、FLASH-2 |
| `Core/App/Src/Menu_Servo.c` | 改 | FLASH-2、CLEAN-2 |
| `Core/App/Src/Menu_OLED.c` | 改 | FLASH-2 |
| `Core/App/Src/User_PWM.c` | 改 | CLEAN-2 |
| `Core/App/Src/User_LED.c` | 改 | CLEAN-1 |
| `Core/App/Inc/Ui_Text.h` | **新增** | FLASH-2 |
| `Core/App/Src/Ui_Text.c` | **新增** | FLASH-2 |
| `CMakeLists.txt` | 改 | BUILD-1 |
| `STM32F103XX_FLASH.ld` | 改 | RAM-5 |
| `cmake/gcc-arm-none-eabi.cmake` | 改 | FLASH-1 |
| `README.md` | 改 | 文档（§11 重写 + 新增 §11A） |
| `OPTIMIZE_MEMO.md` | **新增（本文件）** | 本文件 |
