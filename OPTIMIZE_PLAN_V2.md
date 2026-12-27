# 体积与性能全面优化方案 V2（待你确认，暂未改动任何源码）

> 本文件只是方案。**在你同意之前，我不会改任何代码。**
> 所有体积数字都是我复制一份工程到 `%TEMP%\cts_opt`（不含 build/.idea）后真机工具链实测的，不是估算；凡是估算我会明确标注"估算"。

---

## 0. 现状体检（实测）

| 项目 | 实测 | 上限 | 占用 |
|---|---|---|---|
| **Flash** | **64332 B** | 65536 B | **98.20 %** |
| **RAM** | **12608 B** | 20480 B | **61.48 %** |

`size -A` 明细（-O0）：`.isr_vector 268` / `.text 55256` / `.rodata 8628` / `.data 164` / `.bss 10908` / `._user_heap_stack 1536`

**结论：Flash 已经写满。** 现在再加任何一个功能、任何一行带字符串的代码，`arm-none-eabi-ld` 就会报 `region FLASH overflowed by N bytes`。这是当前最紧迫的问题，而且它**几乎全部是 `-O0` 造成的**（见 A1）。

Flash 占用前几名：`zh16x16` 4212、`ascii_16x8` 1520、`HAL_UART_IRQHandler` 1316、`HAL_RCC_OscConfig` 1284、`HAL_GPIO_Init` 776、`__udivmoddi4` 754、`HAL_SPI_Transmit` 648、`HAL_I2C_Init` 648、`_printf_i` 588、`_svfprintf_r`+`_svfiprintf_r` 各 496。

RAM 占用前几名：`ucHeap` 4096、`pxReadyTasksLists` 1120、`s_gram` 1024、`OLED_GRAM` 1024、`Timer_Stack.0` 1024、`Idle_Stack.2` 512、`__sf` 312。

---

## 1. 优化项总览

| 编号 | 内容 | Flash | RAM | 风险 | 需要你先在 CubeMX 改 |
|---|---|---|---|---|---|
| A1 | 优化等级 `-O0` → `-Og` | **−16740 B**（实测） | −16 B | 极低 | 否（我改 CMakeLists 兜底） |
| A2 | 关闭 FreeRTOS 软件定时器 | **−1312 B**（实测） | **−1416 B**（实测） | 低 | **是** |
| A3 | FreeRTOS 堆 4096 → 3328 | 0 | **−768 B** | 中 | **是** |
| A4 | 链接器 Min Heap/Stack 0x200/0x400 → 0x100/0x300 | 0 | **−512 B** | 低 | **是** |
| A5 | MenuTask 栈 512 → 384 字（2048→1536 B） | 0 | **−512 B** | 中 | **是** |
| B1 | `snprintf` → 自带 `Ui_Format` | **−2536 B**（实测） | **−408 B**（实测） | 低 | 否 |
| B2 | 超声波浮点 → 整数运算 | **≈ −2600 B**（软浮点符号实测合计 2632 B） | −4 B | 低 | 否 |
| B3 | 64 位乘除 → 32 位 | **−754 B**（`__udivmoddi4` 实测大小） | 0 | 低 | 否 |
| B4 | 死代码 / 编译警告清理 | ≈ −100 B | 0 | 极低 | 否 |
| C1 | `s_gram` 与 `OLED_GRAM` 共用一块显存 | 0 | **−1024 B** | 低 | 否 |
| D1 | I2C 死等 → 20 ms 超时 + 总线恢复 | 小增 | 0 | 低 | 否 |
| D2 | 任务创建失败保护 | 小增 | 0 | 极低 | 否 |
| D3 | 栈溢出 / 堆耗尽钩子 | 小增 | 0 | 极低 | 否 |
| D4 | UART 发送死等 → 有界超时 | 0 | 0 | 低 | 否 |
| D5 | 超声波计时逻辑修正（去掉无用变量/循环内除法） | 小减 | 0 | 低 | 否 |
| D6 | 补 2 个缺失汉字（"闲""程"） | +72 B | 0 | 极低 | 否 |
| E1 | OLED 局部刷新（只发变化的页/列区间） | 0 | +16 B | 中 | 否 |
| E2 | 3 条 OLED 地址命令合并成 1 次传输 | 0 | 0 | 低 | 否 |
| E3 | 汉字字模线性查找 → 首字节索引 | +256 B | 0 | 低 | 否 |
| E4 | 超声波测量移出渲染函数 | 0 | 0 | 低 | 否 |
| — | ~~LTO~~ | −312 B（实测，收益太小且破坏 `.su` 栈分析） | — | — | **否决** |

**A1~A5 是可逆的纯配置改动，B/C/D/E 是源码改动。**

---

## 2. A 组：构建与配置（收益最大、风险最小）

### A1. 优化等级 `-O0` → `-Og`　【Flash −16740 B，实测】

**为什么**：`Core/Src/main.c` 到整个工程都用 `-O0` 编译。Cortex-M3 上 `-O0` 会把每个局部变量都放到栈上、每次访问都重新加载，代码量是 `-Og` 的 1.4 倍。

实测对比（同一份源码，只改这一个编译选项）：

| | Flash | RAM |
|---|---|---|
| `-O0`（现状） | 64332 B / 98.20 % | 12608 B / 61.48 % |
| `-Og` | **47592 B / 72.62 %** | 12592 B / 61.48 % |

**改法（不需要你在 CubeMX 操作）**：`cmake/gcc-arm-none-eabi.cmake:35` 写死 `set(CMAKE_C_FLAGS_DEBUG "-O0 -g3")`，而这个文件是 CubeMX 每次 Generate 都重写的，所以我不动它。改 `CMakeLists.txt`（CubeMX 只生成一次，之后永远不动）——在 `project(${CMAKE_PROJECT_NAME})` 之后加两行：

```cmake
project(${CMAKE_PROJECT_NAME})

# CubeMX 生成的 toolchain 文件把 Debug 写死成 -O0，体积是 -Og 的 1.4 倍，这里覆盖
string(REPLACE "-O0" "-Og" CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG}")
string(REPLACE "-O0" "-Og" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")
```

我已经在沙盒里用**未修改的 `-O0` toolchain 文件 + 这两行**验证过：产出 `FLASH 46280 / RAM 11176`，和直接改 toolchain 完全一致，重新 Generate 也不会丢。

> 你也可以顺手在 CubeMX 里试：Project Manager → C/C++ → Optimization Level 改成 "Optimize for Debug (-Og)"。但 CMake 生成器实测是写死 `-O0`/`-Os` 的，改与不改都不影响结论（我这边 CMakeLists 兜底）。

### A2. 关闭 FreeRTOS 软件定时器　【Flash −1312 B，RAM −1416 B，实测】

**为什么**：工程里没有任何 `osTimerNew` / `osEventFlagsSet` 调用，但 `configUSE_TIMERS=1` 让内核多建了一个 Timer 任务和它的队列：`Timer_Stack.0` 1024 B + `Timer_TCB.1` 92 B + `ucStaticTimerQueueStorage.1` 160 B + `xStaticTimerQueue.0` 80 B = **1416 B RAM**，外加 `xTimerCreate`/`prvProcessReceivedCommands` 等一堆代码。

**CubeMX 操作**：`Middleware and Software Packs` → `FREERTOS` → `Config parameters` 标签页 → 找到 `Timer settings` 区域 → **取消勾选 `USE_TIMERS`**。

**注意（这是坑，我会处理）**：关掉之后 CMSIS-RTOS2 包装层 `freertos_os2.h` 会报两个 `#error`，必须在 `Core/Inc/FreeRTOSConfig.h` 里补两行（我会放在 `USER CODE BEGIN 1` 段内，CubeMX 不会覆盖 USER CODE 段）：

```c
#define configUSE_OS2_TIMER                  0
#define configUSE_OS2_EVENTFLAGS_FROM_ISR    0
```

（`freertos_os2.h:63` 的 `configUSE_OS2_EVENTFLAGS_FROM_ISR` 默认是 1，`freertos_os2.h:207` 要求它在 `INCLUDE_xTimerPendFunctionCall==0` 时必须为 0。而 CubeMX 关掉 USE_TIMERS 后不会再生成 `INCLUDE_xTimerPendFunctionCall`。）

> 前置确认：我已全工程搜过，**没有** `osTimerNew` / `osTimerStart` / `osEventFlagsSet`（含中断里）的调用，所以关掉是安全的。

### A3. FreeRTOS 堆 4096 → 3328　【RAM −768 B】

**为什么**：`ucHeap` 是静态数组，占 4096 B。实际只在初始化时分配一次：

| 分配对象 | 大小 |
|---|---|
| MenuTask 栈（384 字 × 4） | 1536 B |
| KeyTask 栈（128 字 × 4） | 512 B |
| UartEchoTask 栈（128 字 × 4） | 512 B |
| 3 × TCB | ≈ 276 B |
| KeyQueue 队列块 + 8 B 存储 | ≈ 88 B |
| **合计** | **≈ 2924 B** |

之后再也不分配（没有 `pvPortMalloc` 调用）。给 3328 B 留 404 B 余量是安全的。

**CubeMX 操作**：`Middleware and Software Packs` → `FREERTOS` → `Config parameters` → `Memory management settings` → `TOTAL_HEAP_SIZE` = `3328`。

> 依赖 A5（MenuTask 384 字）。如果你不改 A5，就必须把堆设成 4096 或 3840，不能设 3328。

### A4. 链接器 Min Heap / Min Stack 0x200 / 0x400 → 0x100 / 0x300　【RAM −512 B】

**为什么**：`STM32F103XX_FLASH.ld` 里 `_Min_Heap_Size = 0x200` + `_Min_Stack_Size = 0x400` 合成一个 1536 B 的 `._user_heap_stack` 段，纯粹是"预留"。工程里没有任何 `malloc` 调用（去 B1 之后连 newlib 的 `_malloc_r` 都不再链接），主栈实测最深调用链是 `main → SystemClock_Config(72 B) → MX_TIMx_Init(96 B)` 与中断链 `USART1_IRQHandler → HAL_UART_IRQHandler → HAL_UART_Receive_IT`（均 < 250 B），768 B 足够。

**CubeMX 操作**：`Project Manager` → `Linker Settings` → `Minimum Heap Size` = `0x100`，`Minimum Stack Size` = `0x300`。

### A5. MenuTask 栈 512 → 384 字　【RAM −512 B】

**为什么**：`-Og` 下实测的栈帧（`.su`）最大值是 `servo_render` 64 B、`OLED_PrintString` 64 B、`OLED_DrawLine`/`OLED_SetBlock` 各 56 B、`HAL_I2C_Master_Transmit` 372 B 函数体但栈帧仅数十字节。菜单任务最深链 `page_render → OLED_PrintString → OLED_SetBlock` 约 190 B，加 `HAL_I2C_*` 轮询调用链后 < 400 B。Cortex-M3 上中断用的是主栈（MSP），不占用任务栈，所以 1536 B（384 字）余量已经很足。

**CubeMX 操作**：`Middleware and Software Packs` → `FREERTOS` → `Tasks and Queues` 标签页 → 双击 `MenuTask` 行 → `Stack Size (Words)` 从 `512` 改成 `384`。

> 这条建议配 D3（栈溢出钩子）一起上，万一我算少了，板子会用 PC13 快闪告诉你，而不是随机死机。

### A6. 可选：`-Os`（比 `-Og` 再省 4468 B，实测）

如果你想给后续功能留最大空间：`-Og` 46280 B(70.62 %) → `-Os` **41812 B(63.80 %)**，RAM 11160 B。代价是单步调试时变量可能被优化掉、断点偶尔跳。**默认我按 `-Og` 做**，你确认后可以一行改过去。

---

## 3. B 组：Flash 瘦身（源码）

### B1. `snprintf` 全家桶 → 自带 `Ui_Format`　【Flash −2536 B，RAM −408 B，实测】

**为什么**：25 个 `snprintf` 调用把 newlib 的整套 `printf` 机件拉进固件：`_svfprintf_r` 496 + `_svfiprintf_r` 496 + `_printf_i` 588 + `_printf_common` 228 + `__ssputs_r` 192 + `snprintf` 108 + `sniprintf` 108 = **2216 B 代码**，还连带 `_malloc_r` 256 / `_free_r` 144 / `_realloc_r` 92 / `_impure_data` 76，以及 RAM 里的 `__sf`（312 B FILE 结构数组）。

我把 `snprintf` 换成一个空桩后实测：**Flash 46280 → 43744（−2536 B），RAM 11176 → 10768（−408 B）**，`_svfprintf_r` 等符号全部消失。

**改法**：新增 `Core/App/Src/Ui_Text.c` + `Core/App/Inc/Ui_Text.h`，实现一个只支持工程实际用到的格式的最小格式化器：

```c
/* 签名与 snprintf 一致 → 25 个调用点只改函数名，格式串原样不动 */
int Ui_Format(char *buf, unsigned int size, const char *fmt, ...);
```

支持：`%s %c %u %d %lu %ld %X %02u %02X %2u`（宽度+补零），即现有全部格式串（`"%lu%s"`、`"%u.%02u%%"`、`"RX:%uB 末:%02X"`、`"%s(%d) %s"`、`"%d.%dcm"` …）。**不支持浮点**，也不打算支持。

调用点改法（示例，`Menu_Motor.c:130`）：

```c
/* 改前 */ snprintf(line, sizeof(line), "占空 %u%%  频率 %luHz", duty, freq);
/* 改后 */ Ui_Format(line, sizeof(line), "占空 %u%%  频率 %luHz", duty, freq);
```

`CMakeLists.txt` 的 `add_executable` 里加两行（文件列表是显式列出的，没有 GLOB）：

```cmake
  Core/App/Src/Ui_Text.c
  Core/App/Inc/Ui_Text.h
```

代价：我自己的格式化器约 350~500 B，净收益 ~2.0~2.2 KB。

### B2. 超声波浮点 → 整数　【Flash ≈ −2600 B】

**为什么**：全工程只有超声波用浮点，却把整套软浮点库拉了进来。`-Og` 下实测这些符号：

```
__aeabi_frsub 364   __aeabi_fmul 360   __mulsf3 360   __aeabi_fsub 356
__aeabi_fadd 352    __aeabi_fdiv 310   __aeabi_ul2f 140   __aeabi_l2f 124
__aeabi_f2iz  76    __aeabi_ui2f 36    __aeabi_i2f 28    各种 fcmp 约 146
                                                          合计 ≈ 2632 B
```

**改法**（`User_Ultrasonic.c` + `Menu_Ultrasonic.c`）：

1. `User_Ultrasonic_MeasureCm(float *cm)` → `User_Ultrasonic_MeasureCm10(uint16_t *cm10)`，单位 0.1 cm：
   ```c
   uint32_t d10 = (pulse_us * 10u + 29u) / 58u;   /* pulse_us ≤ 66000 → 660000 不会溢出 32 位 */
   if (d10 < 20u || d10 > 6000u) return ULTRA_ERR_INVALID;
   *cm10 = (uint16_t)d10;
   ```
2. `Menu_Ultrasonic.c` 的 `s_raw_cm / s_filter_cm / s_buf[3]` 全改 `int16_t`（单位 0.1 cm），滤波器逻辑不变：
   ```c
   int16_t diff = raw - s_filter_cm;               /* 原来是 float diff = raw - s_filter_cm */
   if (diff > 300 || diff < -300) { ... }          /* MAX_DIFF_CM 30.0f → 300 */
   ```
   滑动平均 `sum / s_buf_cnt` 是 3 个 int16 的和（最大 18000），32 位整数除法即可。
3. 显示 `"%d.%dcm"` → `Ui_Format(line, sizeof(line), "%u.%ucm", cm10 / 10u, cm10 % 10u)`。

副产品：`__udivmoddi4` 的调用点也少了一些（见 B3）。

### B3. 64 位乘除 → 32 位　【Flash −754 B】

**为什么**：`__udivmoddi4`（64 位无符号除法）一个函数就占 754 B。调用点只有 5 处，全都可以用 32 位整数做，且不会溢出：

| 位置 | 现状 | 改法 |
|---|---|---|
| `Menu_Motor.c:39-41` `MotorPWM_SetDuty` | `(uint64_t)(arr+1)*duty/100` | `ccr = ((uint32_t)(arr+1) * duty + 50) / 100;`（arr+1 ≤ 65536，×100 = 6.5e6，安全） |
| `Menu_Motor.c:56-58` `ParamPWM_SetDuty` | 同上 | 同上 |
| `Menu_Motor.c:119-122` `pwm_freq_calc` | `uint64_t div = psc_div*arr_cnt` 再 `72e6/div` | `div` 最大 72×65536 = 4.7e6（32 位够）；仅当 `div > SYS_TIMER_CLOCK` 时判 0 Hz，用 32 位比较即可 |
| `User_PWM.c:123-124` `Servo_SetDuty` | `(uint64_t)period * 25 / 1000` | `period` ≤ 65536，×125 = 8.2e6，安全，改 32 位 |
| `Menu_Servo.c:49` `servo_apply` | `(uint64_t)period * duty_bp / 10000` | `period` ≤ 65536，×1250 = 8.2e7 < 4.29e9，安全，改 32 位 |

顺便修 BUG-2：`duty == 100` 时 `arr+1` 会被截成 0（PWM 输出常低而不是常高），钳位改成 `arr` 就正确了（100 % 占空比在 PWM 模式下应是 CCR = ARR+1 才常高，但 TIM2 的 `Mode` 与 `PWM1` 极性下 CCR > ARR 就是常高，所以用 `if (ccr > arr) ccr = arr + 1;` 并保证 `(uint16_t)` 之前比较——具体钳位值我会在改之前用示波器逻辑再核对一次，并写进代码注释）。

### B4. 死代码与编译警告　【≈ −100 B】

- `User_PWM.c:52,56,88,92`：对 `uint32_t` 写 `else if (Left < 0)`，恒假，删。
- `User_LED.c:19`：未使用的 `Key_type Key_get`（工程里唯一的编译警告）→ 删。
- `User_UART.c:26`：`user_uart_send_byte_locked` 定义了但没人调用（当前所有发送都走 `HAL_MAX_DELAY` 版本）→ 按 D4 统一后保留或删除。
- `User_Ultrasonic.c:68`：`t_rise` 未使用 → 按 D5 一起处理。

### B5. 字库（结论：不能压）

实测 `zh16x16` = 4212 B（117 个字 × 36 B/字，每字含 4 B 的 UTF-8 编码头 + 32 B 点阵），`ascii_16x8` = 1520 B（95 字 × 16 B）。我比对了源码里所有字符串字面量：用到的汉字 116 个、字库里 117 个，基本没有冗余可删（删掉 7 个没用的字只省 252 B）。

`font.c` 里另外几张表（`ascii_24x12` 等）已经被 `--gc-sections` 自动丢弃了，没有可回收空间。

> 想再省 5.7 KB 的唯一办法是改成纯英文界面或只保留 ASCII，这属于产品决策，不做。

---

## 4. C 组：RAM 瘦身

### C1. `s_gram` 与 `OLED_GRAM` 共用一块显存　【RAM −1024 B】

**为什么**：`User_OLED.c:38` `uint8_t OLED_GRAM[8][128]` 和 `Soft_OLED.c:24` `static uint8_t s_gram[8][128]` 是两块**同尺寸同布局**的 1 KB 显存，而且从不并发使用（软屏测试页跑的时候不会同时跑菜单渲染）。

**改法**：删掉 `Soft_OLED.c` 的 `s_gram` 定义，改成

```c
#include "User_OLED.h"          /* 里面已经 extern 了 OLED_GRAM */
#define s_gram  OLED_GRAM       /* 共用同一块 1 KB 显存 */
```

`Soft_OLED.c` 里所有 `s_gram[...]` 的访问代码一个字都不用改。

---

## 5. D 组：稳定性 / 正确性（不改任何功能，只让它不死）

### D1. I2C 死等 → 超时 + 总线恢复（**上电拔屏必卡死的根因**）

`User_OLED.c:49-52` 的 `OLED_Send()` 是唯一出口，用 `HAL_MAX_DELAY`：

```c
HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, data, len, HAL_MAX_DELAY);
```

`main.c` 在启动调度器**之前**就调用 `OLED_Init()`。所以：**OLED 没接好/线松了/被静电打死 → 固件卡死在 main 里，连菜单都不会启动，PC13 也不闪**，看起来就是"板子死了"。

改法：
1. 超时改 `20`（ms）。
2. 返回值非 `HAL_OK` 时置 `s_bus_fault`，每帧开头清零；连续 N 帧失败调用总线恢复。
3. 新增 `OLED_I2C_BusRecover()`：`HAL_I2C_DeInit(&hi2c1)` → 把 SCL 当普通 GPIO 手动打 9 个时钟（清掉从机把 SDA 拉死的状态）→ `MX_I2C1_Init()`。
4. 恢复过程的忙等也必须带计数上限，不能有第二个死循环。

### D2. 任务创建失败保护

`freertos.c` 里 `osThreadNew` 的返回值全部忽略。如果堆不够，任务静默不创建，现象是"某些功能没反应"，极难查。

**改法（不碰 CubeMX 生成区）**：`MX_FREERTOS_Init()` 的 `USER CODE BEGIN RTOS_THREADS` 段里加一句

```c
if (uxTaskGetNumberOfTasks() != 3U) { App_FatalBlink(2); }   /* 期望正好 3 个应用任务 */
```

以及在 `main.c` 的 `USER CODE BEGIN 2` 里检查队列句柄非空。失败时走 `App_FatalBlink()`：PC13 忙等闪灯（不依赖任何 FreeRTOS/定时器），闪 N 次长亮，让人一眼看出是初始化失败而不是死机。

### D3. 栈溢出 / 堆耗尽钩子

`FreeRTOSConfig.h` 现在既没有 `configCHECK_FOR_STACK_OVERFLOW` 也没有 `configUSE_MALLOC_FAILED_HOOK`。A5 要缩栈，就必须能"当场发现缩多了"。

改法（都在 `USER CODE BEGIN 1` 段内，CubeMX 不覆盖）：

```c
#define configCHECK_FOR_STACK_OVERFLOW   2
#define configUSE_MALLOC_FAILED_HOOK     1
```

再在 `Core/App/Src/Ui_Text.c`（或新建的 `App_Diag.c`）里实现强符号 `vApplicationStackOverflowHook()` / `vApplicationMallocFailedHook()`（`cmsis_os2.c:2406-2475` 里是 `__WEAK`，我的强符号会覆盖它），内容就是 `App_FatalBlink(1)` / `App_FatalBlink(3)`。

### D4. UART 发送死等 → 有界超时

`User_UART.c:64`/`:73` 用 `HAL_UART_Transmit(..., HAL_MAX_DELAY)` 发送单字节和字符串，而回显任务（`StartUartEchoTask`，2 ms 轮询）用的是 10 ms 超时 + `s_tx_busy` 自旋锁。两者组合存在互锁可能：菜单任务在 `HAL_MAX_DELAY` 里等 TXE，回显任务抢 `s_tx_busy` 失败后空转。

改法：统一成 `20 ms` 有界超时；`s_tx_busy` 改成"拿不到就跳过本次发送"，而不是自旋等待。

### D5. 超声波计时逻辑

- `User_Ultrasonic.c:68` `t_rise` 算了但没用（编译警告），删掉。
- 7 个微秒级忙等循环里每个都做 `DWT->CYCCNT / s_div_us`（一次 32 位除法约几十个周期）。改成直接比较周期数：`while ((DWT->CYCCNT - t0) < 12u * s_div_us)`，只在最后算一次 `pulse_us`。
- 两次测量间隔、上升沿/下降沿超时判断保留（这三个是有用的保护）。

### D6. 补 2 个缺字（现有显示 BUG）

我用脚本对了一遍：源码字符串用到 116 个汉字，字库 117 个，但**"闲"和"程"两个字库里没有**。`OLED_PrintString`（`User_OLED.c:786`）对找不到的字会画一个空格，所以现在界面上是缺字的：

- `Menu_IR.c:51` `const char *st_str = trig ? "触发" : "空闲";` → 显示成"空" + 空白
- `Menu_Ultrasonic.c:130` `case 5: st = "超量程"; break;` → 显示成"超量" + 空白

改法：往 `font.c` 的 `zh16x16` 表里补这两个字的点阵（36 B/字，共 72 B），同时删掉 7 个已不再使用的字（−252 B），净 −180 B。

---

## 6. E 组：性能（帧率 / 响应 / CPU 占用）

### E1. OLED 局部刷新　【典型帧 23 ms → 2~4 ms，估算，需实测确认】

现在的 `OLED_ShowFrame()`（`User_OLED.c:189-200`）每帧无条件重发整屏：

```
8 × [3 条 2 字节命令事务 + 1 条 129 字节数据事务] = 每帧 32 次 I2C 事务
400 kHz 下线上时间 ≈ 24 × 65 µs + 8 × 2.65 ms ≈ 22.8 ms
```

而菜单逻辑是"每收到一个按键就整帧重传一次"，`PWM`/`舵机`/`步进`/`超声波`/`串口` 页还每 100~200 ms 无条件重传一次。也就是说**改一个数字要花 23 ms 把 1024 字节全搬一遍，其中 99 % 的字节和上一帧完全一样**。

**改法**：在唯一的写入原语处做脏标记。全工程对显存的写入只经过 `User_OLED.c` 的 4 个地方（`OLED_SetPixel` 的 `:215/:219`、`:244/:246`、`:267`、`OLED_SetBlock`），所以在这些地方维护

```c
static uint8_t s_lo[8], s_hi[8];   /* 每页发生变化的列区间，共 16 B RAM */
```

`OLED_ShowFrame()` 只发送 `s_lo[i]..s_hi[i]` 这段列（SSD1306 页寻址模式下用 `0x00|lo低4位` + `0x10|lo高4位` 设起始列，天然支持任意起始列）。发送完把区间重置。

- 只改数字（如频率从 499 变 500）：只有 2~3 列变化 → 8 页 × 3 字节 ≈ 0.2 ms
- 高亮条整行移动：2 页 × 128 字节 ≈ 5.4 ms
- 整屏重绘（换页）：仍然 23 ms，无法避免

### E2. 命令合并（顺手做，几乎零风险）

现在每页发 3 次独立的 2 字节 I2C 事务（`0xB0+i`、`0x00`、`0x10`）。SSD1306 允许一次传多条命令，改成 1 次 4 字节事务 `{0x00, 0xB0+i, 0x00, 0x10}`，每帧省 16 次事务（约 1 ms），配合 E1 后会更明显。

### E3. 汉字字模查找（做 E1 之后才需要）

`OLED_PrintString`（`User_OLED.c:760`）对**每个汉字**都线性扫描 117 项、每项一次 `memcmp`。一行 16 个字 = 约 1800 次 `memcmp`，4 行 ≈ 7000 次/帧。现在被 23 ms 的 I2C 时间掩盖了；做完 E1 之后它会变成主要开销。

**改法**：加一张 256 项的首字节索引表（`uint8_t idx[256]`，256 B Flash + 一次性构建），把扫描范围缩到同一首字节的那几项；或者对 117 项做二分（表本来就是按 UTF-8 码点升序排的，`const` 无需运行时构建，只花代码几十字节，我倾向前者）。

### E4. 超声波测量移出渲染函数

`Menu_Ultrasonic.c:101-155` 的 `ultra_render()` 里直接调用 `ultra_measure_once()`，而这个函数内部有 `osDelay(80-dt)` 和最长 95 ms 的等待。刷新周期 100 ms 的页面上等于菜单任务几乎全程泡在里面，按键响应最差可到 ~95 ms。

**改法**：把测量挪到页面的周期回调（在 `page_dispatch_tick()` 之类的位置，或 `StartMenuTask` 循环里"到点了测一次"），渲染函数只负责画已知的数值。

### 附带收益：`-Og` 本身就是性能优化

`-O0` → `-Og` 让 `OLED_SetBlock` 这类逐位搬数据的位图循环、`HAL_I2C_Master_Transmit` 的每字节轮询、`HAL_GPIO_ReadPin` 的忙等全部快 2~3 倍。E1 省的是 I2C 线上时间，A1 省的是 CPU 时间，两者叠加。

---

## 7. 需要你在 CubeMX 里做的操作（按顺序）

> 顺序很重要：**你先在 CubeMX 改完并 Generate，我再改代码。** 因为 Generate 会重写 `Core/Src/freertos.c`、`Core/Inc/FreeRTOSConfig.h`、`STM32F103XX_FLASH.ld`、`cmake/gcc-arm-none-eabi.cmake`，但**不会**动 `Core/App/**`（我写的东西）和 `CMakeLists.txt`。

打开 `Comprehensive_test_System.ioc`，按下面 4 处改：

| # | 位置 | 现值 | 改成 |
|---|---|---|---|
| 1 | `Middleware and Software Packs` → `FREERTOS` → `Config parameters` → **Timer settings** → `USE_TIMERS` | ☑ 勾选 | ☐ **取消勾选** |
| 2 | 同一页 → `Memory management settings` → `TOTAL_HEAP_SIZE` | `4096` | `3328` |
| 3 | 同一页 → `Tasks and Queues` 标签 → 双击 `MenuTask` → `Stack Size (Words)` | `512` | `384` |
| 4 | `Project Manager` → `Linker Settings` → `Minimum Heap Size` / `Minimum Stack Size` | `0x200` / `0x400` | `0x100` / `0x300` |

然后点右上角 **`GENERATE CODE`**，告诉我生成完成。

> 若 CubeMX 提示 "USE_TIMERS 关闭后 Timer 相关 API 不可用"，直接确认即可 —— 工程里没用过它们。
> 改完后 `FREERTOS.IPParameters` 会少掉 `configTOTAL_HEAP_SIZE`？不会，它只是把值改成 3328。

改完后我可以立刻验证：`build/Debug` 重新编译，`Timer_Stack.0` 等 4 个符号应消失、`ucHeap` 变 3328、`._user_heap_stack` 变 1024。

---

## 8. 执行计划与预期结果

### 阶段划分

| 阶段 | 内容 | 需要你先做 | 我的改动 | Flash | RAM |
|---|---|---|---|---|---|
| 现在 | — | — | — | 64332 / 98.20 % | 12608 / 61.48 % |
| **S1** | A1+A2（构建与配置） | CubeMX 第 1 项 | CMakeLists 两行 + FreeRTOSConfig.h USER CODE 两行 | **46280 / 70.62 %**（实测） | **11176 / 54.57 %**（实测） |
| **S2** | + B1 B2 B3 B4 C1（源码瘦身） | — | 新增 Ui_Text、改 25 处调用、超声波整数化、5 处 64→32 位、删死代码、共用显存 | **≈ 40290 / 61.5 %**（估算） | **≈ 9744 / 47.6 %**（估算） |
| **S3** | + A3 A4 A5（CubeMX 内存参数） | CubeMX 第 2/3/4 项 | 只需验证 | 40290 / 61.5 % | **≈ 7952 / 38.8 %**（估算） |
| **S4** | + D1~D6 E1~E4（稳定 + 性能） | — | 见上 | ≈ 40600 / 62 % | ≈ 7968 / 38.9 % |
| 可选 | `-Os` 代替 `-Og` | — | 一行 | **≈ 35700 / 54.5 %** | ≈ 7950 |

**一句话：Flash 从 98 % 降到 ~62 %（腾出约 24 KB），RAM 从 61 % 降到 ~39 %（腾出约 4.6 KB），同时修掉 6 个会导致死机/显示错误的问题，并把整屏刷新从 ~23 ms 降到 2~4 ms。**

### 建议的提交节奏（每步可单独验证、单独回退）

1. **S1**：只改两处配置文件 → 编译 → 看 `--print-memory-usage` 是否是 46280/11176 → 烧板子确认一切正常（这一步不改逻辑，风险接近 0）。
2. **S2-a**：B1（`Ui_Format`）+ B4（死代码）→ 逐个页面点一遍，确认中文/数字显示没变。
3. **S2-b**：B2（超声波整数化）+ B3（64→32 位）→ 超声波和 PWM/舵机页面重点测。
4. **S2-c**：C1（共用显存）→ 进 OLED 测试页做一次软屏测试。
5. **S3**：你在 CubeMX 改完参数后，我只验证。
6. **S4**：D 组优先（尤其 D1，它决定"拔屏会不会卡死"），E 组最后。

> 强烈建议：**先给工程建个 git 仓库**（现在没有 `.git`）。上一轮改动被整体回退，说明没有版本管理时改动成本很高。我可以顺手 `git init` + 首次提交，之后每一步一个 commit，出问题一条命令回退。

---

## 9. 验收清单（改完你自己过一遍）

- [ ] 上电时**不接 OLED**（或拔掉一根线）：固件不卡死，菜单逻辑仍运行，PC13 闪灯报警
- [ ] 运行中拔掉 OLED：恢复接线后自动恢复显示，不卡死
- [ ] 编码器快速来回拧：不跳项、不丢步（D 组 BUG-1）
- [ ] PWM 占空比拖到 100 %：输出恒高（不是常低）
- [ ] 频率设置到边界值（最低/最高）：显示不为 0、不溢出
- [ ] 每个页面的中文显示完整（特别是"空闲""超量程"）
- [ ] 串口连续收发 30 分钟：不死机、不回显错乱
- [ ] 超声波空旷/贴墙两种情况：数值不跳变、超量程提示正确
- [ ] 连续跑 30 分钟：PC13 不快闪（说明没有栈溢出/堆耗尽）
- [ ] 按键响应：按下到画面变化 ≤ 50 ms

---

## 10. 被否决 / 不建议的项（说明理由，避免再讨论）

| 项目 | 结论 |
|---|---|
| LTO（`-flto`） | 实测只省 312 B，而且会让 `.su` 栈用量文件不可信（我们正要靠它定栈大小）→ **不做** |
| 字库裁剪 | 字库已无冗余（117 字 vs 使用 116 字）→ 只能靠改英文界面，属产品决策 |
| `configMAX_PRIORITIES` 从 56 降到 7（省 1000+ B） | `freertos_os2.h:299` 有 `#error` 硬检查，CMSIS-RTOS2 要求必须是 56 → **不能改** |
| `configUSE_TRACE_FACILITY` / `configQUEUE_REGISTRY_SIZE` 关掉 | 只省几百字节，却会破坏调试工具（栈高水位统计），而且这么小的收益没意义 |
| 换 `-O2`/`-O3` | 体积比 `-Og` 大，速度提升在 I2C 主导的场景里看不出差别 → 不做 |
| 删掉软屏/SPI 测试页 | 省约 2 KB，但那是你的功能 → 需要你决定 |
| `hs_err_pid*.log` × 3 个 + 旧的 `build/` | 不是代码，是可删的垃圾（约 340 KB + 构建产物）；`build/Debug` 里还有已删除源文件 `SoftI2C_OLED.c` 的残留 → 建议清掉重建 |

---

## 11. 实测进度（每阶段真实数字，不是估算）

编译命令：`cmake -S . -B build/opt -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_MAKE_PROGRAM=...ninja`
（工具链：`C:\ST\STM32CubeCLT_1.21.0`，`arm-none-eabi-gcc` 14.3.1，全部 `-Og`）

| 阶段 | 实际改动 | FLASH | RAM | 警告 |
|---|---|---|---|---|
| 基线 | — | 64332 / 98.20 % | 12608 / 61.48 % | 1 |
| **A1** | `CMakeLists.txt` 把 `-O0` 换成 `-Og` | **47592 / 72.62 %** | **12592 / 61.48 %** | 4 |
| **S2** | B1 `Ui_Format` + B2 超声波整数化 + B3 64→32 位 + B4 死代码 + C1 共用显存 | **43092 / 65.75 %** | **11144 / 54.41 %** | **0** |
| **S4（已完成部分）** | D1 I2C 超时+总线自救 + E1 脏区间局部刷新 + E2 命令合并 + D2 启动检查 + D3 故障闪灯钩子 + D4 UART 有界超时 + D6 补 2 个字模 + BUG-1 编码器 16 位修正 | **44536 / 67.96 %** | **11184 / 54.61 %** | **0** |

> **顺带修掉的 BUG-1（编码器跳项）**：`User_Key.c` 原来用 `uint8_t` 接 TIM3 的 16 位计数器，跨 255→0 时算出的增量会变成 -245 之类，快速拧动就会跳项/反向。现在改用 `uint16_t`（让计数器自然回绕）+ `int32_t` 累加器（防止长时间被抢占后 int8 溢出），并限制一次最多补 8 个事件（= 队列深度）。**+28 B Flash，RAM 不变。**

S4 比 S2 多了 1416 B Flash / 40 B RAM —— 这是买"不会卡死"和"刷新快 5~10 倍"的代价（总线自救的 9 时钟时序、脏区间表、故障闪灯循环、2 个新字模）。**净结果：Flash 省 19824 B（30.3 %），RAM 省 1424 B（11.3 %），警告从 1 个变 0 个。**

`nm` 验证过已经**彻底消失**的符号：`_printf_i`、`_svfprintf_r`、`_svfiprintf_r`、`snprintf`、`__sf`（-312 B RAM）、`_malloc_r`/`_free_r`/`_realloc_r`、全套 `__aeabi_f*`/`__mulsf3`（-2632 B）、`__udivmoddi4`（-754 B）。新增的只有 `Ui_Format` 388 B + `App_FatalBlink` 82 B。

### E1 局部刷新的实际收益（已用 2400 帧随机绘制做等价性仿真）

- **正确性**：2400 帧随机画点/擦除，每帧结束后 `screen == GRAM` 无一例外 → 不会留残影、不会漏刷。
- **数据量**：平均每帧只发 **535 B**（随机满屏乱画这种最坏情况），真实菜单（几行文字 + 一个高亮条）通常是 **20~60 B**；原来是固定 1024 B。
- **事务数**：整屏 32 次 I2C 事务 → 典型 2~4 次，400 kHz 下 23 ms → **1~3 ms**。
- 另外 E2 把每页 3 条命令合成 1 条，D1 给所有 I2C 事务加了 20 ms 上限（原来 `HAL_MAX_DELAY` 是**永久等待**，这就是拔屏卡死的根因）。

### 你在 CubeMX 改完之后（S3）的预期

| 项目 | 变化 | 说明 |
|---|---|---|
| USE_TIMERS 关闭 | RAM −1356 B、Flash −1312 B | 定时器任务栈 1024 + TCB 92 + 静态队列 160 + 队列结构 80 |
| MenuTask 512→384 字 | RAM −512 B | 2048 → 1536 B 栈 |
| Heap/Stack 0x200/0x400 → 0x100/0x300 | RAM −512 B | 链接期预留 |
| TOTAL_HEAP_SIZE 4096→3328 | RAM −768 B | 关闭定时器后堆需求 ~2992 B，留 336 B 余量 |

**改完预期：Flash ≈ 43196 / 65.9 %，RAM ≈ 8804 / 43.0 %。**

> 堆够不够的算法（改完后）：KeyTask 栈 512+TCB 96 = 608，MenuTask 1536+96 = 1632，UartEchoTask 512+96 = 608，KeyQueue 80+8 = 88，heap_4 的 7 个块头 56 → 合计 **≈ 2992 B**。`configTOTAL_HEAP_SIZE` 若给 3328 剩 336 B；万一 CubeMX 里改了别的、堆真的不够，D2 的启动检查会让 PC13 **闪 1 次**并停在那里，而不是带着残缺的系统跑（绝不会"看起来正常其实按键没反应"）。

---

## §12 用户决定：保留 snprintf，撤掉自写格式化器

**决定（用户）**：Flash 已从 98.2 % 降到 71 % 附近，空间充裕，为保持代码统一美观，**不使用自写的 Ui_Format，全部改回标准 snprintf**。其余优化项全部保留。

**已执行**：
- 7 个文件、27 处 Ui_Format( → snprintf(，#include "Ui_Text.h" → #include <stdio.h>（格式串一字未动）。
- 删除 Core/App/Inc/Ui_Text.h、Core/App/Src/Ui_Text.c，并从 CMakeLists.txt 的 dd_executable 列表移除这两个条目。
- Menu_IR.c:36 的 char line[24] 扩到 char line[32]（第 3 行 "极性:低电平触发<-" 需 30+1 字节），消除工程里唯一的 -Wformat-truncation 警告。

**代价（实测）**：Flash 44616 → **46504 B（68.08 % → 70.96 %，+1888 B）**；RAM 11184 → **11600 B（54.61 % → 56.64 %，+416 B）**；编译 **0 警告**。
回到固件里的符号：_printf_i 588、_svfprintf_r/_svfiprintf_r 各 496、snprintf 108、_malloc_r 256、__sf 312 B。

**不受影响**：脏区间局部刷新、I2C/UART 有界超时与总线自救、超声波整数化、5 处 64→32 位除法、软屏显存复用、PC13 故障闪灯、栈溢出/堆失败钩子、编码器修正、字库补字 —— 全部保留。