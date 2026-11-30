# 第 1 课：UART DMA + IDLE、ADC + TIM + DMA、I2C SHT30

这一课把“能打印”推进到“能收、能采、能读传感器”。仍然不要上 FreeRTOS，先把三条外设链路分别打通，每条链路都要有可量化的验收。每天结束都要有一个能独立演示的版本，做不完就砍 OLED，不要跳步骤。

> 引脚速查：UART = `PA9/PA10`；ADC = `PA0`；I2C = `PB6/PB7`；1 kHz 测试点 = `PA6`；LED = `PC13`；按键 = `PA1`；SWD = `PA13/PA14`。详细接线见 3.2。

## 1. 本周目标

| 模块 | 目标 | 验收 |
|---|---|---|
| UART | USART1 + RX DMA + IDLE，收不定长数据，环形缓冲，完整回显 | PC 发 1/10/64/256/500 字节，回显逐字节一致，溢出计数为 0 |
| ADC | TIM3 触发 ADC1_IN0，DMA 循环搬运，1 kHz 采样 | 10 s 统计 1000 Hz ±1%，10 分钟无覆盖，mV 值随电位器变化 |
| I2C | I2C1 读 SHT30，超时、重试、CRC、错误计数 | 温湿度稳定；拔掉传感器不卡死，1 s 内标记离线，插回 2 s 内恢复 |
| OLED | 可选：显示温度、湿度、ADC、错误计数 | 5 Hz 刷新，不影响 UART 和 ADC |

本周结束时应该能回答：

- UART 的 IDLE 中断是什么，DMA 循环模式下怎么知道收到了多少字节。
- 为什么环形缓冲区要单生产者/单消费者，`volatile` 和内存屏障各解决什么问题。
- 为什么用定时器触发 ADC，而不是在 `while (1)` 里软件触发。
- DMA 半传输/传输完成回调怎么实现“双缓冲”，处理一半时另一半在做什么。
- SHT30 的 7 位地址、CRC8、测量命令和超时恢复怎么做。

## 2. 时间和顺序

| 天 | 内容 | 当天必须有的输出 |
|---|---|---|
| 第 1-2 天 | UART + DMA + IDLE + 环形缓冲 + 回显 | PC 任意长度回显，溢出计数可读 |
| 第 3-4 天 | ADC + TIM3 触发 + DMA + 1 kHz | 串口输出 min/max/avg mV 和采样率 |
| 第 5 天 | I2C1 + SHT30 + 超时/重试/错误计数 | 温湿度日志，拔插不卡死 |
| 第 6-7 天 | 整合 + OLED（可选）+ 10 分钟连续测试 | 三条链路同时跑，记录指标 |

原则：

- 一次只加一个外设。UART 没回显通过，不要碰 ADC；ADC 没到 1 kHz，不要碰 I2C。
- 每个模块先做“最小可验证版本”，再加错误计数和恢复逻辑。
- 不要在中断里 `printf`、`HAL_Delay`、动态分配内存。
- 所有缓冲区用静态数组，先把 RAM 预算算清楚。

## 3. 准备工作

### 3.1 硬件

需要：

- `STM32F103C8T6` 最小系统板
- `ST-Link V2`
- `USB-TTL`（CH340 或 CP2102）
- 10K 电位器模块
- SHT30 温湿度模块
- 杜邦线、面包板
- 可选：0.96 寸 I2C OLED（SSD1306，地址 `0x3C`）
- 可选：逻辑分析仪（验证 1 kHz 和 I2C 时序）

### 3.2 引脚总表（先看这一张）

#### 3.2.1 本周实际使用的引脚

| 实验 | 功能 | 外设信号 | 引脚 | 配置/状态 | 外部接到 | 备注 |
|---|---|---|---|---|---|---|
| 全部 | SWDIO | `SYS_JTMS-SWDIO` | `PA13` | `Serial Wire` | ST-Link SWDIO | 调试口，不要当 GPIO |
| 全部 | SWCLK | `SYS_JTCK-SWCLK` | `PA14` | `Serial Wire` | ST-Link SWCLK | 调试口，不要当 GPIO |
| 全部 | 电源 | 3.3V / GND | 3.3V / GND | — | ST-Link 3.3V / GND | 只用一个电源 |
| 全部 | 启动 | BOOT0 | BOOT0 | `0` | GND | 从主 Flash 启动 |
| 全部 | LED | GPIO_Output | `PC13` | Output Push-Pull | 板载 LED | 低电平点亮 |
| 全部/按键 | KEY | GPIO_Input | `PA1` | Input Pull-up | 按键到 GND | 松开高、按下低 |
| UART | 串口 TX | `USART1_TX` | `PA9` | AF Push-Pull | USB-TTL RXD | 115200-8-N-1 |
| UART | 串口 RX | `USART1_RX` | `PA10` | Input | USB-TTL TXD | TX/RX 必须交叉 |
| ADC | 模拟输入 | `ADC1_IN0` | `PA0` | Analog | 电位器 OUT | 0-3.3 V，禁止 5 V |
| ADC | 1 kHz 测试点 | `TIM3_CH1` | `PA6` | AF Push-Pull | 逻辑分析仪 CH0 | 1 kHz 方波，50% 占空比 |
| I2C | 时钟 | `I2C1_SCL` | `PB6` | AF Open-Drain | SHT30 SCL / OLED SCL | 需要上拉 |
| I2C | 数据 | `I2C1_SDA` | `PB7` | AF Open-Drain | SHT30 SDA / OLED SDA | 需要上拉 |
| I2C | 传感器电源 | 3.3V / GND | 3.3V / GND | — | SHT30 VCC / GND | 不要接 5 V |

#### 3.2.2 片上资源（不是引脚，但配置时容易混）

| 资源 | 用途 | 配置 |
|---|---|---|
| `DMA1 Channel 5` | `USART1_RX` | `Circular`，Byte / Byte，High |
| `DMA1 Channel 4` | `USART1_TX` | `Normal`，Byte / Byte，Medium |
| `DMA1 Channel 1` | `ADC1` | `Circular`，Half Word / Half Word，High |
| `TIM3 TRGO` | ADC1 外部触发 | `Update Event`，1 kHz |
| `TIM3_CH1` | PA6 测试点 | `PWM Generation CH1`，1 kHz，50% |
| `USART1 global interrupt` | IDLE / 错误处理 | Enabled |
| `DMA1 Ch1/Ch4/Ch5 global interrupt` | DMA 完成 / 错误 | Enabled |

#### 3.2.3 按实验阶段接线

| 阶段 | 只接这些 | 先不要接 |
|---|---|---|
| 第 1 步 UART | `PA9`、`PA10`、GND、ST-Link 3.3V/GND | 电位器、SHT30、OLED |
| 第 2 步 ADC | 再加 `PA0`、3.3V/GND、`PA6` 测试点 | SHT30、OLED |
| 第 3 步 I2C | 再加 `PB6`、`PB7`、3.3V/GND | OLED |
| 可选 OLED | `PB6/PB7` 与 SHT30 并联，地址 `0x3C` | — |

#### 3.2.4 最小接线图

```text
USB-TTL                     STM32F103C8T6
TXD    ───────────────────► PA10  (USART1_RX)
RXD    ◄─────────────────── PA9   (USART1_TX)
GND    ──────────────────── GND
VCC    ────── 不接

电位器                       STM32F103C8T6
VCC    ──────────────────── 3.3V
GND    ──────────────────── GND
OUT    ──────────────────── PA0   (ADC1_IN0)

SHT30                        STM32F103C8T6
VCC    ──────────────────── 3.3V
GND    ──────────────────── GND
SCL    ──────────────────── PB6   (I2C1_SCL)
SDA    ──────────────────── PB7   (I2C1_SDA)

逻辑分析仪 CH0 ──────────── PA6   (TIM3_CH1，1 kHz 测试点)
ST-Link SWDIO ───────────── PA13
ST-Link SWCLK ───────────── PA14
ST-Link GND ─────────────── GND
ST-Link 3.3V ────────────── 3.3V
```

#### 3.2.5 引脚冲突和注意事项

- `PA13/PA14` 是 SWD 调试口，CubeMX 里保持 `Serial Wire`，不要改成 GPIO。
- `PA9/PA10` 是 USART1 默认映射，不需要重映射。
- `PA0` 是 `ADC1_IN0`，只能输入 0-3.3 V；不要接 5 V 或负电压。
- `PA1` 是按键输入，使用内部上拉；不要把它配成 `TIM2_CH2`，否则和按键冲突。
- `PA6` 是 `TIM3_CH1` 测试点；如果以后接 SPI1 的 W25Q64，`PA6` 是 `SPI1_MISO`，二者只能选一个。
- `PB6/PB7` 是 I2C1，必须开漏 + 上拉；SHT30 和 OLED 共用这两根线，地址不同（`0x44` / `0x3C`）。
- `PC13` 是板载 LED，低电平点亮；不要用它驱动大电流负载。
- 只用一个电源：ST-Link 供 3.3 V 时，USB-TTL 的 VCC 不接。
- 所有模块共地；先接 GND，再接 3.3 V，最后接信号线。

#### 3.2.6 接线检查顺序

1. 断电，先接所有 GND。
2. 接 3.3 V。
3. 接信号线（`PA9/PA10`、`PA0`、`PB6/PB7`、`PA6`）。
4. 上电，用万用表量模块 VCC 是否为 3.3 V。
5. 先只跑 UART，确认日志/回显，再接 ADC 和 I2C。

### 3.3 资源预算

F103C8T6 只有 64 KB Flash、20 KB SRAM。本周建议起点：

| 项目 | 大小 | 说明 |
|---|---:|---|
| UART RX DMA 缓冲 | 128 B | DMA 循环写入 |
| UART RX 环形缓冲 | 1024 B | 吸收回显时的突发数据 |
| UART TX 缓冲 | 128 B | 单次 DMA 发送，未完成前不能覆盖 |
| ADC DMA 缓冲 | 512 B | 256 个 `uint16_t`，半缓冲 128 个 |
| OLED 帧缓冲（可选） | 1024 B | 128×64 单色，1 bit/像素 |
| 其他全局变量 | < 200 B | 计数器、状态、配置 |

这些加起来约 3 KB，给 FreeRTOS 和任务栈留足空间。第 0 课的 `heap 0x200`、`stack 0x400` 本周仍然够用。

## 4. 工程准备

### 4.1 打开工程

在 STM32CubeIDE 中打开：

```text
project/sensor_terminal/sensor_terminal.ioc
```

本周会在 `.ioc` 里新增：

- `DMA1 Channel 1`：ADC1
- `DMA1 Channel 4`：USART1_TX
- `DMA1 Channel 5`：USART1_RX
- `TIM3`：1 kHz 触发和 PA6 测试点
- `I2C1`：PB6/PB7

当前工程的 `stm32f1xx_hal_conf.h` 里 `HAL_I2C_MODULE_ENABLED` 和 `HAL_TIM_MODULE_ENABLED` 还是注释状态。不要手改这个文件；在 CubeMX 里启用 I2C1 和 TIM3 后重新生成，CubeMX 会自动打开对应模块并把驱动文件加进工程。

### 4.2 新增文件

为了本周少折腾 IDE，先把新增文件放在 CubeIDE 工程内部：

```text
project/sensor_terminal/Core/Inc/ringbuf.h
project/sensor_terminal/Core/Src/ringbuf.c
project/sensor_terminal/Core/Inc/bsp_uart.h
project/sensor_terminal/Core/Src/bsp_uart.c
project/sensor_terminal/Core/Inc/bsp_adc.h
project/sensor_terminal/Core/Src/bsp_adc.c
project/sensor_terminal/Core/Inc/bsp_sht30.h
project/sensor_terminal/Core/Src/bsp_sht30.c
test/test_ringbuf.c
```

`ringbuf.c` 不包含 HAL，可以单独在 PC 上测试。第 2 周引入 FreeRTOS 时，再把纯逻辑文件移到 `firmware/`（可新建 `firmware/util`），HAL 胶水移到 `firmware/bsp`，接口不变。

### 4.3 生成代码的注意事项

- 勾选 `Keep User Code when re-generating`。
- 只在自己的 `USER CODE BEGIN/END` 区域写代码。
- `main.c` 的初始化顺序由 CubeMX 生成；不要手动把 `MX_DMA_Init()` 放到 UART/ADC 后面。DMA 必须先初始化。
- 每次改完 `.ioc` 先 Build 一次，确认没有因为驱动文件缺失或中断函数重复而报错。

## 5. 第 1 部分：UART DMA + IDLE + 环形缓冲

### 5.1 目标

PC 通过 USB-TTL 发送任意长度的数据，板子原样回显。要求：

- 不用“收一个字节进一次中断”的方式。
- RX 用 DMA 搬运，IDLE 中断负责“这一批数据结束”的通知。
- 中断里只把数据复制进环形缓冲，不做解析、不打印。
- 主循环从环形缓冲取数据，再用 TX DMA 回显。

### 5.2 CubeMX 配置

本段只使用两个信号引脚：`PA9 = USART1_TX`，`PA10 = USART1_RX`。`PA13/PA14` 保持 SWD，不要改成 GPIO。

`Connectivity -> USART1`：

- Mode：`Asynchronous`
- Baud Rate：`115200`
- Word Length：`8 Bits`
- Parity：`None`
- Stop Bits：`1`
- Flow Control：`None`

`USART1 -> DMA Settings`：

| Direction | DMA Request | Channel | Mode | Data Width | Priority |
|---|---|---|---|---|---|
| RX | `USART1_RX` | `DMA1 Channel 5` | `Circular` | Byte / Byte | High |
| TX | `USART1_TX` | `DMA1 Channel 4` | `Normal` | Byte / Byte | Medium |

`System Core -> NVIC`：

- `USART1 global interrupt`：Enabled
- `DMA1 channel 4 global interrupt`：Enabled
- `DMA1 channel 5 global interrupt`：Enabled
- USART1 抢占优先级建议 1，DMA 建议 1 或 2；本周没有 RTOS，先不用纠结。

说明：

- RX 必须用 `Circular`，这样 DMA 不会在一批数据结束后停下来。
- TX 用 `Normal`，每次发送完由 DMA 传输完成中断通知。
- `HAL_UARTEx_ReceiveToIdle_DMA()` 需要 USART1 全局中断来处理 IDLE；只开 DMA 中断不够。

### 5.3 环形缓冲

先写一个不依赖 HAL 的环形缓冲。它只支持一个生产者、一个消费者：

- 生产者：UART 接收回调，只写 `head`。
- 消费者：主循环，只写 `tail`。
- `head`、`tail` 都是 32 位无符号数，自由增长，回绕用掩码。
- 缓冲区大小必须是 2 的幂。
- 满了以后丢新数据，并累加 `overflow`，不覆盖旧数据。

`Core/Inc/ringbuf.h`：

```c
#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>

typedef struct {
    uint8_t *buf;
    uint32_t size;          /* 必须是 2 的幂 */
    volatile uint32_t head; /* 只由生产者写 */
    volatile uint32_t tail; /* 只由消费者写 */
    volatile uint32_t overflow;
} ringbuf_t;

void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t size);
uint32_t ringbuf_write(ringbuf_t *rb, const uint8_t *data, uint32_t len);
uint32_t ringbuf_read(ringbuf_t *rb, uint8_t *data, uint32_t len);
uint32_t ringbuf_count(const ringbuf_t *rb);

#endif
```

`Core/Src/ringbuf.c`：

```c
#include "ringbuf.h"

#if defined(__arm__)
#define RB_BARRIER() __asm volatile("dmb" ::: "memory")
#else
#define RB_BARRIER() __asm volatile("" ::: "memory")
#endif

void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t size)
{
    if (rb == 0 || storage == 0 || size == 0u) {
        return;
    }
    rb->buf = storage;
    rb->size = size;
    rb->head = 0;
    rb->tail = 0;
    rb->overflow = 0;
}

uint32_t ringbuf_count(const ringbuf_t *rb)
{
    return rb->head - rb->tail;
}

uint32_t ringbuf_write(ringbuf_t *rb, const uint8_t *data, uint32_t len)
{
    uint32_t free_space;

    if (rb == 0 || data == 0 || len == 0u) {
        return 0;
    }

    free_space = rb->size - (rb->head - rb->tail);
    if (len > free_space) {
        rb->overflow += len - free_space;
        len = free_space;
    }

    for (uint32_t i = 0; i < len; i++) {
        rb->buf[(rb->head + i) & (rb->size - 1u)] = data[i];
    }

    RB_BARRIER();
    rb->head += len;
    return len;
}

uint32_t ringbuf_read(ringbuf_t *rb, uint8_t *data, uint32_t len)
{
    uint32_t available;

    if (rb == 0 || data == 0 || len == 0u) {
        return 0;
    }

    available = rb->head - rb->tail;
    if (len > available) {
        len = available;
    }

    for (uint32_t i = 0; i < len; i++) {
        data[i] = rb->buf[(rb->tail + i) & (rb->size - 1u)];
    }

    RB_BARRIER();
    rb->tail += len;
    return len;
}
```

主机侧测试 `test/test_ringbuf.c`：

```c
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ringbuf.h"

static void test_basic(void)
{
    uint8_t storage[8];
    ringbuf_t rb;
    uint8_t out[8];

    ringbuf_init(&rb, storage, sizeof(storage));
    assert(ringbuf_count(&rb) == 0);
    assert(ringbuf_write(&rb, (const uint8_t *)"abc", 3) == 3);
    assert(ringbuf_count(&rb) == 3);
    memset(out, 0, sizeof(out));
    assert(ringbuf_read(&rb, out, sizeof(out)) == 3);
    assert(memcmp(out, "abc", 3) == 0);
    assert(ringbuf_count(&rb) == 0);
}

static void test_wrap(void)
{
    uint8_t storage[8];
    ringbuf_t rb;
    uint8_t out[8];
    uint8_t in[8] = {0, 1, 2, 3, 4, 5, 6, 7};

    ringbuf_init(&rb, storage, sizeof(storage));
    assert(ringbuf_write(&rb, in, 6) == 6);
    assert(ringbuf_read(&rb, out, 6) == 6);
    assert(ringbuf_write(&rb, in, 6) == 6);
    assert(ringbuf_read(&rb, out, 6) == 6);
    assert(memcmp(out, in, 6) == 0);
}

static void test_full_and_overflow(void)
{
    uint8_t storage[8];
    ringbuf_t rb;
    uint8_t out[8];
    uint8_t in[10] = {0};

    ringbuf_init(&rb, storage, sizeof(storage));
    assert(ringbuf_write(&rb, in, 8) == 8);
    assert(ringbuf_write(&rb, in, 1) == 0);
    assert(rb.overflow == 1);
    assert(ringbuf_read(&rb, out, sizeof(out)) == 8);
    assert(ringbuf_count(&rb) == 0);
}

int main(void)
{
    test_basic();
    test_wrap();
    test_full_and_overflow();
    printf("ALL RINGBUF TESTS PASSED\n");
    return 0;
}
```

编译运行：

```powershell
gcc -std=c99 -Wall -Wextra -Werror -I project/sensor_terminal/Core/Inc `
    test/test_ringbuf.c project/sensor_terminal/Core/Src/ringbuf.c -o test_ringbuf.exe
.\test_ringbuf.exe
```

如果机器上没有 host gcc，先用 `arm-none-eabi-gcc -fsyntax-only` 做语法检查；真正执行测试等装好 MinGW/MSYS2 或上板后再补。

关键点：

- `head - tail` 用无符号减法，即使 32 位计数器回绕，差值仍然正确。
- `& (size - 1)` 等价于取模，但要求 `size` 是 2 的幂。
- `volatile` 只保证每次访问都去内存读，不保证多生产者安全。这里必须严格遵守 SPSC 契约。
- `RB_BARRIER()` 保证数据写完再发布 `head`，消费者读到的数据是完整的。Cortex-M3 用 `__DMB()`；PC 测试用编译器屏障。

### 5.4 UART BSP

`Core/Inc/bsp_uart.h`：

```c
#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>
#include "stm32f1xx_hal.h"

void bsp_uart_init(void);
void bsp_uart_poll(void);
void bsp_uart_echo_poll(void);
void bsp_uart_flush(void);

uint32_t bsp_uart_write(const uint8_t *data, uint32_t len);
uint32_t bsp_uart_read(uint8_t *dst, uint32_t len);
uint32_t bsp_uart_available(void);
uint32_t bsp_uart_rx_overflow_count(void);
uint32_t bsp_uart_tx_overflow_count(void);
uint32_t bsp_uart_error_count(void);

#endif
```

`Core/Src/bsp_uart.c`：

```c
#include "bsp_uart.h"
#include "ringbuf.h"
#include "usart.h"

#include <string.h>

#define RX_DMA_SIZE   128u
#define RX_RING_SIZE  1024u
#define TX_RING_SIZE  512u
#define TX_BUF_SIZE   128u

static uint8_t rx_dma_buf[RX_DMA_SIZE];
static uint8_t rx_ring_storage[RX_RING_SIZE];
static uint8_t tx_ring_storage[TX_RING_SIZE];
static uint8_t tx_buf[TX_BUF_SIZE];

static ringbuf_t rx_ring;
static ringbuf_t tx_ring;
static volatile uint16_t rx_last_pos;
static volatile uint8_t tx_busy;
static volatile uint8_t restart_pending;
static volatile uint32_t error_count;

void bsp_uart_init(void)
{
    ringbuf_init(&rx_ring, rx_ring_storage, RX_RING_SIZE);
    ringbuf_init(&tx_ring, tx_ring_storage, TX_RING_SIZE);
    rx_last_pos = 0;
    tx_busy = 0;
    restart_pending = 0;
    error_count = 0;

    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) != HAL_OK) {
        error_count++;
        restart_pending = 1;
    }
}

static void uart_push_dma_pos(uint16_t pos, uint32_t event)
{
    uint16_t half = RX_DMA_SIZE / 2u;

    if (event == HAL_UART_RXEVENT_TC) {
        pos = RX_DMA_SIZE;
        if (rx_last_pos < pos) {
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],
                                (uint32_t)(pos - rx_last_pos));
        } else {
            /* 上一次也是 TC：DMA 已经整圈回绕，缓冲里是完整的新一圈。 */
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[0], RX_DMA_SIZE);
        }
    } else if (event == HAL_UART_RXEVENT_HT) {
        pos = half;
        if (rx_last_pos < pos) {
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],
                                (uint32_t)(pos - rx_last_pos));
        } else {
            /* 先补上一圈的后半段，再复制新一圈的前半段。 */
            if (rx_last_pos < RX_DMA_SIZE) {
                (void)ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],
                                    (uint32_t)(RX_DMA_SIZE - rx_last_pos));
            }
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[0], (uint32_t)pos);
        }
    } else {
        /* IDLE：pos 可能等于 last，表示没有新数据，直接返回。 */
        if (pos == rx_last_pos) {
            return;
        }
        if (pos > rx_last_pos) {
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],
                                (uint32_t)(pos - rx_last_pos));
        } else {
            (void)ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],
                                (uint32_t)(RX_DMA_SIZE - rx_last_pos));
            if (pos > 0u) {
                (void)ringbuf_write(&rx_ring, &rx_dma_buf[0], (uint32_t)pos);
            }
        }
    }

    rx_last_pos = pos;
}

/* HAL 在 IDLE、半传输、传输完成时都会调用这个回调。
 * IDLE 时 Size 是当前位置；HT/TC 时 Size 是半/全长度。
 * 必须结合事件类型判断是否整圈回绕。
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART1) {
        uart_push_dma_pos(Size, (uint32_t)HAL_UARTEx_GetRxEventType(huart));
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) {
        return;
    }

    error_count++;
    rx_last_pos = 0;

    /* TX 错误时 HAL 可能已经中止发送，清掉 busy 让主循环重新泵队列。 */
    if (huart->gState == HAL_UART_STATE_READY) {
        tx_busy = 0;
    }

    /* RX 错误后 HAL 会把 RxState 恢复为 READY，这时才需要重新启动接收。 */
    if (huart->RxState == HAL_UART_STATE_READY) {
        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) != HAL_OK) {
            restart_pending = 1;
        }
    } else {
        restart_pending = 1;
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) {
        tx_busy = 0;
    }
}

void bsp_uart_poll(void)
{
    if (restart_pending) {
        if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) == HAL_OK) {
            restart_pending = 0;
        }
    }

    if (!tx_busy) {
        uint32_t n = ringbuf_read(&tx_ring, tx_buf, TX_BUF_SIZE);
        if (n > 0u) {
            tx_busy = 1;
            if (HAL_UART_Transmit_DMA(&huart1, tx_buf, (uint16_t)n) != HAL_OK) {
                tx_busy = 0;
                error_count++;
            }
        }
    }
}

void bsp_uart_echo_poll(void)
{
    uint8_t buf[64];
    uint32_t n = ringbuf_read(&rx_ring, buf, sizeof(buf));
    if (n > 0u) {
        (void)bsp_uart_write(buf, n);
    }
}

uint32_t bsp_uart_write(const uint8_t *data, uint32_t len)
{
    return ringbuf_write(&tx_ring, data, len);
}

void bsp_uart_flush(void)
{
    uint32_t start = HAL_GetTick();

    while ((ringbuf_count(&tx_ring) > 0u || tx_busy) &&
           (HAL_GetTick() - start < 1000u)) {
        bsp_uart_poll();
    }
}

uint32_t bsp_uart_read(uint8_t *dst, uint32_t len)
{
    return ringbuf_read(&rx_ring, dst, len);
}

uint32_t bsp_uart_available(void)
{
    return ringbuf_count(&rx_ring);
}

uint32_t bsp_uart_rx_overflow_count(void)
{
    return rx_ring.overflow;
}

uint32_t bsp_uart_tx_overflow_count(void)
{
    return tx_ring.overflow;
}

uint32_t bsp_uart_error_count(void)
{
    return error_count;
}
```

这里最容易错的三个点：

1. `HAL_UARTEx_RxEventCallback` 在 IDLE 时 `Size` 是“当前位置”，在 HT/TC 时是半/全长度，都不是“本次新增长度”。只比较位置还不够：连续两次 TC 时位置都是 128，必须用 `HAL_UARTEx_GetRxEventType()` 区分 HT/TC/IDLE；TC 且 `last == pos` 时表示整圈都是新数据。
2. 所有发送都走 `tx_ring`：回显和 `printf` 都调用 `bsp_uart_write()`，由 `bsp_uart_poll()` 统一喂给 TX DMA。不要让 `printf` 走阻塞发送、回显走 DMA，否则两者会抢 USART1。
3. `tx_buf` 在 DMA 完成前不能覆盖。`tx_busy` 必须在调用 `HAL_UART_Transmit_DMA` 之前置 1，在 `HAL_UART_TxCpltCallback` 里清 0。

注意：`printf` 现在是非阻塞的。如果 `tx_ring` 满了，多出来的数据会被丢弃并累加 `tx_ring.overflow`。启动日志可以用 `bsp_uart_flush()` 等它发完；正常运行时要定期调用 `bsp_uart_poll()`。

如果面试要求你手写 IDLE，流程是：在 `USART1_IRQHandler` 里判断 `UART_FLAG_IDLE`，清 IDLE 标志，读 `__HAL_DMA_GET_COUNTER(huart1.hdmarx)` 算出 DMA 当前位置，把新增数据复制到环形缓冲，最后调用 `HAL_UART_IRQHandler(&huart1)` 处理错误。`HAL_UARTEx_ReceiveToIdle_DMA` 帮你封装的就是这套逻辑。

### 5.5 主循环

先让 `printf` 也走同一条 TX 环形缓冲。在 `main.c` 的 `USER CODE BEGIN Includes` 加 `#include <stdio.h>` 和 `#include "bsp_uart.h"`，在 `USER CODE BEGIN 4` 加：

```c
int _write(int file, char *ptr, int len)
{
    (void)file;
    (void)bsp_uart_write((const uint8_t *)ptr, (uint32_t)len);
    return len;
}
```

`syscalls.c` 里的 `_write` 是 weak 的，这里定义一个强符号会覆盖它。这样 `printf` 只是把数据放进 `tx_ring`，由 `bsp_uart_poll()` 统一用 DMA 发出去。

在 `main.c` 的 `MX_USART1_UART_Init()` 之后调用 `bsp_uart_init()`，需要立即输出的启动日志用 `bsp_uart_flush()` 等它发完：

```c
/* USER CODE BEGIN 2 */
bsp_uart_init();
setvbuf(stdout, NULL, _IONBF, 0);
printf("boot uart dma\r\n");
bsp_uart_flush();
/* USER CODE END 2 */

while (1)
{
    bsp_uart_poll();
    bsp_uart_echo_poll();
}
```

注意：

- `bsp_uart_poll()` 必须频繁调用，它同时负责重启接收和把 TX 环形缓冲喂给 DMA。
- 回显测试时不要同时打印日志，否则 PC 收到的回显数据里会混入 `boot`/`tick` 文本。
- 不要在中断或 HardFault 里调用 `printf`。HardFault 里请用直接轮询 `USART1->SR/TXE` 的 raw 发送函数，或者只保存现场后复位；`printf` 依赖的队列不是多生产者安全的。
- 如果第 0 课的 HardFault 里已经写了 `printf`，现在改成直接轮询 `USART1->SR` 的 `TXE` 位并写 `USART1->DR`，不要走 `tx_ring`。
- 如果 `tx_ring` 满了，多出来的日志会被丢弃并累加 `tx_overflow`，不会卡住主循环。

### 5.6 验证

先装 Python 依赖：

```powershell
python -m pip install -r host/requirements.txt
```

用下面的脚本做逐字节回显测试。把 `COM5` 换成你的端口：

```python
import serial

PORT = "COM5"

ser = serial.Serial(PORT, 115200, timeout=2)

for n in (1, 10, 64, 256, 500):
    data = bytes((i % 251 for i in range(n)))
    ser.reset_input_buffer()
    ser.write(data)
    got = ser.read(n)
    print(f"{n:4d} bytes: {'PASS' if got == data else 'FAIL'} got={len(got)}")

ser.close()
```

验收：

- 1/10/64/256/500 字节全部 PASS。
- 连续发 100 轮，0 次长度不一致。
- 发送过程中观察 `bsp_uart_rx_overflow_count()` 和 `bsp_uart_tx_overflow_count()`，正常回显都应为 0。
- 拔掉 USB-TTL 再插回，程序不重启，回显恢复。
- 用逻辑分析仪看 PA9，能看出 115200 的位宽；IDLE 不是引脚信号，是 UART 内部状态。

### 5.7 常见问题

| 现象 | 优先检查 |
|---|---|
| 完全没有回显 | TX/RX 是否交叉、COM 口、波特率、`bsp_uart_init()` 是否调用 |
| 只回显第一个字节 | TX 完成回调没清 `tx_busy`，或 DMA1 Channel4 中断没开 |
| 回显长度对但内容错 | DMA 数据宽度不是 Byte，或环形缓冲大小不是 2 的幂 |
| 大量数据后丢包 | 主循环被 `HAL_Delay` 阻塞，或 RX/TX 环形缓冲太小 |
| 短数据要等很久才回显 | USART1 全局中断没开，IDLE 没进；或 RX DMA 不是 Circular |
| PC 收到的数据混入日志 | 回显测试时还在 `printf`，两者共用 USART1 |
| `tx_overflow` 增长 | 日志太多、TX 环形缓冲太小，或 `bsp_uart_poll()` 调用不够频繁 |
| 偶发乱码 | 时钟不是 72 MHz、HSE 没起振、波特率配置错 |
| 拔插后不恢复 | `HAL_UART_ErrorCallback` 没有重新启动接收 |

## 6. 第 2 部分：ADC + TIM3 + DMA，1 kHz 采样

### 6.1 先纠正一个 F103 的触发源问题

F103 的 ADC1/ADC2 外部触发源里没有 `TIM2_TRGO`，只有：

- `TIM1_CC1`
- `TIM1_CC2`
- `TIM2_CC2`
- `TIM3_TRGO`
- `TIM4_CC4`
- `EXT_IT11`

计划里写“TIM2 触发”时，在 F103 上实际要落到 `TIM2_CC2`，而 `TIM2_CH2` 是 PA1，已经被按键占用。为了不和按键冲突，本课改用 **TIM3_TRGO**：

- TIM3 更新事件 -> TRGO -> ADC1 启动转换。
- TIM3_CH1 同时输出 1 kHz 方波到 PA6，作为逻辑分析仪的测试点。
- TIM2 留给后面的 PWM 或输入捕获。

这不是“偷懒”，而是看参考手册后做的引脚和触发源取舍。面试时能讲清楚这个限制，比背“TIM2 触发 ADC”更有价值。

### 6.2 CubeMX 配置

本段新增：`PA0 = ADC1_IN0`，`PA6 = TIM3_CH1`（1 kHz 测试点）。`TIM3 TRGO` 是芯片内部信号，不占引脚；`PA1` 不要配成 `TIM2_CH2`。

`Timers -> TIM3`：

- Clock Source：`Internal Clock`
- Prescaler：`71`
- Counter Period：`999`
- auto-reload preload：`Enable`
- Channel1：`PWM Generation CH1`
- Pulse：`500`
- `Trigger Output (TRGO) Parameters -> Trigger Event Selection`：`Update Event`

计算：

```text
TIM3 时钟 = 72 MHz（APB1 定时器时钟）
计数频率 = 72 MHz / (71 + 1) = 1 MHz
更新频率 = 1 MHz / (999 + 1) = 1 kHz
```

`Analog -> ADC1`：

- Scan Conversion Mode：`Disabled`
- Continuous Conversion Mode：`Disabled`
- Discontinuous Conversion Mode：`Disabled`
- External Trigger Conversion Source：`Timer 3 Trigger Out event`
- External Trigger Conversion Edge：`Rising Edge`
- Data Alignment：`Right`
- Number of Conversion：`1`
- Rank 1：`Channel 0`
- Sampling Time：`55.5 Cycles`

`ADC1 -> DMA Settings`：

| DMA Request | Channel | Mode | Data Width | Priority |
|---|---|---|---|---|
| `ADC1` | `DMA1 Channel 1` | `Circular` | Half Word / Half Word | High |

`System Core -> NVIC`：

- `DMA1 channel 1 global interrupt`：Enabled

说明：

- 采样时间选 55.5 个 ADC 周期，是为了让 10K 电位器的源阻抗有时间给采样电容充电。1.5 周期适合低阻抗信号，电位器可能读不准。
- ADC 时钟是 12 MHz，转换时间约 `(55.5 + 12.5) / 12 MHz = 5.67 us`，1 kHz 周期 1000 us，余量很大。
- DMA 必须 Circular，否则 256 个样本后就停止。

### 6.3 ADC BSP

`Core/Inc/bsp_adc.h`：

```c
#ifndef BSP_ADC_H
#define BSP_ADC_H

#include <stdint.h>

void bsp_adc_init(void);
void bsp_adc_poll(void);

uint32_t bsp_adc_sample_count(void);
uint32_t bsp_adc_overwrite_count(void);

#endif
```

`Core/Src/bsp_adc.c`：

```c
#include "bsp_adc.h"
#include "adc.h"
#include "tim.h"

#include <stdio.h>

#define ADC_BUF_LEN   256u
#define ADC_HALF_LEN  (ADC_BUF_LEN / 2u)

static uint16_t adc_buf[ADC_BUF_LEN];

static volatile uint32_t half_events;
static volatile uint32_t full_events;
static volatile uint32_t sample_count;
static volatile uint32_t overwrite_count;

static uint32_t half_seen;
static uint32_t full_seen;

static void adc_report(const uint16_t *p, uint32_t n)
{
    uint32_t min_mv = 0xFFFFFFFFu;
    uint32_t max_mv = 0;
    uint32_t sum_mv = 0;

    for (uint32_t i = 0; i < n; i++) {
        uint32_t mv = ((uint32_t)p[i] * 3300u + 2047u) / 4095u;
        if (mv < min_mv) {
            min_mv = mv;
        }
        if (mv > max_mv) {
            max_mv = mv;
        }
        sum_mv += mv;
    }

    printf("adc min=%lu max=%lu avg=%lu mV\r\n",
           (unsigned long)min_mv,
           (unsigned long)max_mv,
           (unsigned long)(sum_mv / n));
}

void bsp_adc_init(void)
{
    half_events = 0;
    full_events = 0;
    sample_count = 0;
    overwrite_count = 0;
    half_seen = 0;
    full_seen = 0;

    (void)HAL_ADCEx_Calibration_Start(&hadc1);
    /* HAL F1 的接口参数是 uint32_t*，但 DMA 配置为 Half Word，实际仍是 uint16_t 数组。 */
    (void)HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_BUF_LEN);

    /* TIM3_CH1 输出 1 kHz 方波，同时 TIM3_TRGO 触发 ADC。
     * HAL_TIM_PWM_Start 会启动计数器，不需要再调用 HAL_TIM_Base_Start。
     */
    (void)HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        half_events++;
        sample_count += ADC_HALF_LEN;
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        full_events++;
        sample_count += ADC_HALF_LEN;
    }
}

void bsp_adc_poll(void)
{
    uint32_t h = half_events;
    uint32_t f = full_events;

    if (h != half_seen) {
        if ((h - half_seen) > 1u) {
            overwrite_count += (h - half_seen - 1u);
        }
        half_seen = h;
        adc_report(&adc_buf[0], ADC_HALF_LEN);
    }

    if (f != full_seen) {
        if ((f - full_seen) > 1u) {
            overwrite_count += (f - full_seen - 1u);
        }
        full_seen = f;
        adc_report(&adc_buf[ADC_HALF_LEN], ADC_HALF_LEN);
    }
}

uint32_t bsp_adc_sample_count(void)
{
    return sample_count;
}

uint32_t bsp_adc_overwrite_count(void)
{
    return overwrite_count;
}
```

关键点：

- DMA 写前半缓冲时，主循环处理后半；`HAL_ADC_ConvHalfCpltCallback` 和 `HAL_ADC_ConvCpltCallback` 分别表示两半就绪。
- 回调只累加事件计数，不做换算和打印。换算和 `printf` 放在主循环。
- `ADC_BUF_LEN = 256`，半缓冲 128 个样本。1 kHz 下每 128 ms 一个半缓冲事件，主循环必须在这 128 ms 内处理完。
- `overwrite_count` 统计“主循环没来得及处理”的事件数。它不是 DMA 溢出，而是数据可能已被下一轮覆盖。

### 6.4 主循环和采样率统计

```c
static uint32_t last_rate_tick;
static uint32_t last_rate_samples;

/* 初始化之后 */
last_rate_tick = HAL_GetTick();
last_rate_samples = bsp_adc_sample_count();

while (1)
{
    bsp_uart_poll();
    bsp_uart_echo_poll();
    bsp_adc_poll();

    if ((HAL_GetTick() - last_rate_tick) >= 10000u) {
        uint32_t now = HAL_GetTick();
        uint32_t samples = bsp_adc_sample_count();
        uint32_t ds = samples - last_rate_samples;
        uint32_t dt = now - last_rate_tick;
        uint32_t hz = (ds * 1000u) / dt;

        printf("adc_rate=%lu Hz overwrite=%lu\r\n",
               (unsigned long)hz,
               (unsigned long)bsp_adc_overwrite_count());

        last_rate_tick = now;
        last_rate_samples = samples;
    }
}
```

### 6.5 验证

1. 电位器拧到最小、中间、最大，串口应看到接近 `0`、`1650`、`3300 mV` 的 avg 值。
2. 10 秒统计一次采样率，目标 `1000 Hz ±1%`。
3. 逻辑分析仪接 PA6，应看到 1 kHz、50% 占空比方波。这个方波和 ADC 触发同源，用来证明定时器真的在跑。
4. 连续跑 10 分钟，`overwrite=0`。
5. 用万用表量电位器输出，和串口 avg 值对比，误差应在几十 mV 以内。

### 6.6 常见问题

| 现象 | 优先检查 |
|---|---|
| 读数一直 0 或 4095 | PA0 是否接对、电位器是否供电、ADC 校准是否调用 |
| 读数不随电位器变化 | ADC 通道不是 Channel 0，或 DMA 写到了别的缓冲 |
| 采样率不是 1 kHz | TIM3 预分频/周期、APB1 定时器时钟、是否误用 36 MHz 计算 |
| 数据偶尔跳变 | 采样时间太短、地线太长、电源噪声、电位器接触不良 |
| `overwrite` 增长 | 主循环打印太多或被 `HAL_Delay` 阻塞 |
| 进入 HardFault | ADC 缓冲类型/长度不对，或 DMA 数据宽度不是 Half Word |

## 7. 第 3 部分：I2C1 读 SHT30

### 7.1 接线和地址

| SHT30 | F103 |
|---|---|
| VCC | 3.3 V |
| GND | GND |
| SCL | PB6 |
| SDA | PB7 |

SHT30 的 7 位地址是 `0x44`。HAL 的 `HAL_I2C_Master_Transmit/Receive` 需要左移后的 8 位地址：

```text
0x44 << 1 = 0x88
```

如果模块自带上拉，不要再外加；如果没有，SCL/SDA 到 3.3 V 各加 4.7 kΩ。

### 7.2 CubeMX 配置

本段只用：`PB6 = I2C1_SCL`，`PB7 = I2C1_SDA`。SHT30 和 OLED 共用这两根线。

`Connectivity -> I2C1`：

- Mode：`I2C`
- Speed Mode：`Standard Mode`，100 kHz
- 引脚：PB6 = I2C1_SCL，PB7 = I2C1_SDA

先用 100 kHz 跑通，再尝试 400 kHz。SHT30 支持 400 kHz，但杜邦线和模块上拉会影响稳定性。

### 7.3 SHT30 命令和 CRC

单次测量、高重复性、开启时钟拉伸：

```text
命令：0x2C 0x06
等待：20 ms（高重复性最大 15 ms）
读取：6 字节
```

6 字节布局：

| 字节 | 含义 |
|---:|---|
| 0 | 温度高字节 |
| 1 | 温度低字节 |
| 2 | 温度 CRC8 |
| 3 | 湿度高字节 |
| 4 | 湿度低字节 |
| 5 | 湿度 CRC8 |

CRC8 参数：多项式 `0x31`，初始值 `0xFF`，不反转，不异或。

换算：

```text
温度 = -45 + 175 * raw_t / 65535      单位：摄氏度
湿度 = 100 * raw_rh / 65535           单位：%RH
```

为了不使用浮点 `printf`，代码里用 0.01 为单位：

```text
temp_x100 = -4500 + 17500 * raw_t / 65535
hum_x100  = 10000 * raw_rh / 65535
```

### 7.4 SHT30 BSP

`Core/Inc/bsp_sht30.h`：

```c
#ifndef BSP_SHT30_H
#define BSP_SHT30_H

#include <stdint.h>

typedef struct {
    int16_t temp_x100;
    uint16_t hum_x100;
    uint8_t online;
} sht30_data_t;

void bsp_sht30_init(void);
uint8_t bsp_sht30_read(sht30_data_t *out);

uint32_t bsp_sht30_error_count(void);
uint32_t bsp_sht30_retry_count(void);
uint32_t bsp_sht30_crc_error_count(void);

#endif
```

`Core/Src/bsp_sht30.c`：

```c
#include "bsp_sht30.h"
#include "i2c.h"

#define SHT30_ADDR  (0x44u << 1)

static uint32_t error_count;
static uint32_t retry_count;
static uint32_t crc_error_count;

static uint8_t sht30_crc8(const uint8_t *data, uint32_t len)
{
    uint8_t crc = 0xFFu;

    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8u; b++) {
            if ((crc & 0x80u) != 0u) {
                crc = (uint8_t)((crc << 1) ^ 0x31u);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

void bsp_sht30_init(void)
{
    error_count = 0;
    retry_count = 0;
    crc_error_count = 0;
}

uint8_t bsp_sht30_read(sht30_data_t *out)
{
    uint8_t cmd[2] = {0x2C, 0x06};
    uint8_t raw[6];
    HAL_StatusTypeDef st = HAL_ERROR;

    if (out == 0) {
        return 0;
    }

    for (uint32_t attempt = 0; attempt < 3u; attempt++) {
        st = HAL_I2C_Master_Transmit(&hi2c1, SHT30_ADDR, cmd, sizeof(cmd), 20);
        if (st == HAL_OK) {
            HAL_Delay(20);
            st = HAL_I2C_Master_Receive(&hi2c1, SHT30_ADDR, raw, sizeof(raw), 20);
        }

        if (st == HAL_OK) {
            if (sht30_crc8(&raw[0], 2) != raw[2] ||
                sht30_crc8(&raw[3], 2) != raw[5]) {
                crc_error_count++;
                retry_count++;
                continue;
            }

            uint16_t t_raw = ((uint16_t)raw[0] << 8) | raw[1];
            uint16_t h_raw = ((uint16_t)raw[3] << 8) | raw[4];

            out->temp_x100 = (int16_t)(-4500 + (int32_t)((17500u * t_raw) / 65535u));
            out->hum_x100 = (uint16_t)((10000u * h_raw) / 65535u);
            out->online = 1;
            return 1;
        }

        retry_count++;
    }

    error_count++;
    out->online = 0;

    /* 总线可能被从机拉死，尝试重新初始化 I2C 外设。
     * 更彻底的恢复是手动翻转 SCL 9 次再发 STOP，留作扩展。
     */
    HAL_I2C_DeInit(&hi2c1);
    (void)HAL_I2C_Init(&hi2c1);

    return 0;
}

uint32_t bsp_sht30_error_count(void)
{
    return error_count;
}

uint32_t bsp_sht30_retry_count(void)
{
    return retry_count;
}

uint32_t bsp_sht30_crc_error_count(void)
{
    return crc_error_count;
}
```

说明：

- `HAL_Delay(20)` 在单任务阶段可以接受；第 2 周要换成 `vTaskDelay`，不能让一个任务阻塞整条链路。
- 3 次都失败后标记离线，并重新初始化 I2C。程序不能停在 `while (1)` 或无限重试。
- 如果总线彻底卡死，`HAL_I2C_DeInit/Init` 不一定能恢复，需要手动把 SCL 翻转 9 次再产生 STOP。这个作为扩展，不列入本周必做。

### 7.5 主循环读取

```c
static uint32_t last_sht_tick;

last_sht_tick = HAL_GetTick();

while (1)
{
    bsp_uart_poll();
    bsp_uart_echo_poll();
    bsp_adc_poll();

    if ((HAL_GetTick() - last_sht_tick) >= 1000u) {
        sht30_data_t d;
        last_sht_tick += 1000u;

        if (bsp_sht30_read(&d)) {
            int32_t t = d.temp_x100;
            int32_t t_abs = (t < 0) ? -t : t;
            printf("sht30 t=%s%ld.%02ld C h=%lu.%02lu %%RH\r\n",
                   (t < 0) ? "-" : "",
                   (long)(t_abs / 100), (long)(t_abs % 100),
                   (unsigned long)(d.hum_x100 / 100),
                   (unsigned long)(d.hum_x100 % 100));
        } else {
            printf("sht30 offline err=%lu retry=%lu crc=%lu\r\n",
                   (unsigned long)bsp_sht30_error_count(),
                   (unsigned long)bsp_sht30_retry_count(),
                   (unsigned long)bsp_sht30_crc_error_count());
        }
    }
}
```

### 7.6 验证

- 室温下温度和湿度合理，用手捂住传感器能看到温湿度变化。
- 连续读 100 次，CRC 错误为 0。
- 拔掉 SHT30 的 VCC 或 SCL，程序继续跑，日志出现 `offline`，错误计数增长。
- 插回去，2 秒内恢复在线。
- 用逻辑分析仪看 PB6/PB7：能看到起始条件、地址 `0x88`、ACK、命令 `0x2C 0x06` 和 6 字节数据。

### 7.7 常见问题

| 现象 | 优先检查 |
|---|---|
| 一直 NACK | 地址是否用 `0x44 << 1`、上拉是否接、SCL/SDA 是否反、模块是否 3.3 V |
| 读到全 0 或全 FF | 命令是否发对、等待时间是否够、是否读错地址 |
| CRC 一直错 | 线太长、上拉太弱、时钟太快、CRC 多项式写错 |
| 程序卡死 | 超时时间设成无限、在中断里调用阻塞 I2C、失败后没有退出 |
| 插回后不恢复 | 只重试没有重新初始化 I2C，或总线被从机拉死 |

## 8. 第 4 部分：OLED（可选）

OLED 不新增引脚：`PB6 = SCL`，`PB7 = SDA`，地址 `0x3C`，与 SHT30 共用 I2C1。

如果时间不够，直接跳过，不影响本周主链路验收。要做的话：

- 型号：SSD1306，128×64，I2C 地址 `0x3C`（HAL 用 `0x78`）。
- 帧缓冲 128×64/8 = 1024 B。
- 刷新率 5 Hz 即可，不要每个循环都刷。
- I2C 建议 400 kHz；100 kHz 下刷一整屏约 100 ms，会挤压 ADC 处理时间。
- 显示内容：温度、湿度、ADC mV、UART/I2C/ADC 错误计数。
- 不要在中断里刷新 OLED，不要在刷新时长时间关中断。
- 如果用了第三方库，先看它的 RAM 占用和是否使用动态内存。

## 9. 整合主循环

三条链路都通过后，再合并到一个 `main.c`。初始化顺序：

```c
HAL_Init();
SystemClock_Config();

MX_GPIO_Init();
MX_DMA_Init();        /* 必须在 ADC/UART 之前 */
MX_ADC1_Init();
MX_USART1_UART_Init();
MX_TIM3_Init();
MX_I2C1_Init();

bsp_uart_init();
bsp_adc_init();
bsp_sht30_init();
```

主循环建议：

```c
uint32_t last_sht_tick = HAL_GetTick();
uint32_t last_rate_tick = HAL_GetTick();
uint32_t last_rate_samples = bsp_adc_sample_count();

while (1)
{
    bsp_uart_poll();
    bsp_uart_echo_poll();
    bsp_adc_poll();

    if ((HAL_GetTick() - last_sht_tick) >= 1000u) {
        sht30_data_t d;
        last_sht_tick += 1000u;
        (void)bsp_sht30_read(&d);
        /* 打印温湿度 */
    }

    if ((HAL_GetTick() - last_rate_tick) >= 10000u) {
        uint32_t now = HAL_GetTick();
        uint32_t samples = bsp_adc_sample_count();
        uint32_t ds = samples - last_rate_samples;
        uint32_t dt = now - last_rate_tick;
        printf("rate=%lu Hz adc_ovf=%lu rx_ovf=%lu tx_ovf=%lu uart_err=%lu\r\n",
               (unsigned long)((ds * 1000u) / dt),
               (unsigned long)bsp_adc_overwrite_count(),
               (unsigned long)bsp_uart_rx_overflow_count(),
               (unsigned long)bsp_uart_tx_overflow_count(),
               (unsigned long)bsp_uart_error_count());
        last_rate_tick = now;
        last_rate_samples = samples;
    }
}
```

时间预算：

- ADC 半缓冲 128 ms，主循环一次必须小于 128 ms。
- SHT30 一次读 20 ms，3 次重试最坏 60 ms 以上；如果刚好撞上 ADC 事件，可能丢一次处理。先记录 `overwrite`，第 2 周用 RTOS 解耦。
- 串口打印一行约几十字节，115200 下几毫秒；不要在 1 kHz 频率下每毫秒打印。
- OLED 整屏刷新在 100 kHz 下约 100 ms，会明显挤压时间；要么用 400 kHz，要么降低刷新率。

## 10. 本周验收

| 项目 | 测试方法 | 目标 |
|---|---|---|
| UART 回显 | 1/10/64/256/500 字节各 100 轮 | 全部一致，`rx_ovf=0`、`tx_ovf=0` |
| UART 异常恢复 | 拔插 USB-TTL | 程序不重启，回显恢复 |
| ADC 采样率 | 10 s 统计 `sample_count` | 1000 Hz ±1% |
| ADC 连续性 | 连续跑 10 分钟 | `adc_ovf=0` |
| ADC 数值 | 电位器 0/50/100% | 约 0/1650/3300 mV，误差几十 mV 内 |
| ADC 触发 | 逻辑分析仪看 PA6 | 1 kHz 方波，50% 占空比 |
| SHT30 正常 | 连续读 100 次 | CRC 错误 0，温湿度合理 |
| SHT30 掉线 | 拔掉 VCC 或 SCL | 1 s 内 `offline`，程序不卡死 |
| SHT30 恢复 | 插回 | 2 s 内恢复在线 |
| 资源 | `.map` 文件 | 记录 Flash/RAM，给 RTOS 留余量 |
| 代码审查 | 搜索 ISR 内调用 | 无 `printf`、`HAL_Delay`、`malloc` |

验收记录模板：

```text
日期：
板子：
供电方式：
串口端口：

UART：1/10/64/256/500 字节 -> PASS/FAIL，ovf=
ADC：rate= Hz，10 分钟 ovf=，0/50/100% 时 avg= / / mV
SHT30：温度= ，湿度= ，拔掉后 offline 时间= ，插回恢复时间=
资源：Flash= ，RAM= 
异常：HardFault 次数= ，其他=
备注：
```

## 11. 常见问题总表

| 现象 | 根因方向 | 处理 |
|---|---|---|
| 串口完全没数据 | 接线、时钟、下载、COM 口 | 先确认第 0 课还能打印 |
| 串口乱码 | HSE/波特率/数据位 | 量时钟，确认 115200-8-N-1 |
| 回显丢字节 | 环形缓冲溢出、TX 覆盖 | 看 `rx_ovf`/`tx_ovf`，检查 `tx_busy` |
| `printf` 和回显互相干扰 | 两者分别走阻塞发送和 DMA | 统一走 `tx_ring`，只由 `bsp_uart_poll()` 发送 |
| ADC 不更新 | TIM3 没启动、触发源错、DMA 非 Circular | 看 PA6 是否有 1 kHz 方波 |
| ADC 值跳 | 采样时间短、地线长、电源噪声 | 加长采样时间，缩短地线，取平均 |
| ADC 覆盖 | 主循环慢、打印多 | 减少打印，先只累加统计 |
| SHT30 NACK | 地址、上拉、接线、电源 | 用 I2C 扫描确认地址 |
| SHT30 CRC 错 | 时序、上拉、CRC 实现 | 降速到 100 kHz，检查 CRC 多项式 |
| 程序卡死 | 阻塞 I2C、无限等待、ISR 里 `HAL_Delay` | 所有等待加超时，ISR 只置标志 |
| HardFault | 缓冲区越界、空指针、栈溢出 | 看 CFSR/HFSR，检查数组长度和指针 |

## 12. 这一课的核心知识点

### 12.1 UART 和 DMA

- 115200-8-N-1 一帧 10 bit，理论吞吐约 11520 B/s。
- STM32F1 的 USART1_RX 固定用 DMA1 Channel5，USART1_TX 固定用 DMA1 Channel4。
- IDLE 中断表示“总线空闲了一个帧时间”，适合判断一批不定长数据结束。
- Circular DMA 下，回调里的位置来自 DMA 剩余计数，必须自己维护上次位置并处理回绕。
- 环形缓冲的核心是 `head/tail`、2 的幂掩码、SPSC 契约、溢出策略和内存屏障。
- `volatile` 解决“每次都从内存读写”，不解决多生产者竞争，也不等于原子操作。
- `printf` 最好重定向到同一个 TX 环形缓冲，由主循环统一喂 DMA；不要让阻塞发送和 DMA 同时操作 USART1。

### 12.2 ADC、TIM 和 DMA

- 12 位 ADC，`3.3 V / 4095 ≈ 0.806 mV/LSB`。
- 采样时间要匹配源阻抗；高阻抗电位器用 55.5 周期，低阻抗信号可以用更短。
- 定时器触发比软件循环触发确定性好，不会因为主循环延迟而抖动。
- F103 的 ADC1 不能直接选 TIM2_TRGO；本课用 TIM3_TRGO，避开 PA1 按键冲突。
- DMA Circular + 半传输/传输完成回调实现双缓冲：处理一半时，DMA 写另一半。
- 半缓冲周期 = 半缓冲样本数 / 采样率；主循环必须小于这个周期。

### 12.3 I2C 和 SHT30

- I2C 是开漏总线，必须外部上拉；SCL/SDA 不能推挽强驱动。
- 7 位地址 `0x44` 在 HAL 里要左移成 `0x88`。
- 起始、地址、ACK/NACK、数据、停止；时钟拉伸是从机让主机等它。
- SHT30 单次高重复性命令 `0x2C06`，等待 20 ms，读 6 字节，两个 3 字节组各带 CRC8。
- CRC8 多项式 `0x31`、初值 `0xFF`。
- 所有 I2C 操作都要有超时；失败后重试、计数、标记离线，必要时重新初始化总线。

### 12.4 调试方法

- 先测量再改代码：PA6 方波证明定时器，`sample_count` 证明采样率，`overflow` 证明处理不过来。
- 一次只改一个变量：先 UART，再 ADC，再 I2C，最后整合。
- 每个错误都要有计数器，不要只看“有没有打印”。
- 记录基线：Flash、RAM、采样率、错误计数、测试时长。后面做 24 小时测试时才有对比。

## 13. 提交和记录

建议每完成一个部分就提交一次：

```text
feat: uart dma idle ring buffer echo
feat: tim3 triggered adc dma 1khz
feat: sht30 i2c timeout retry
docs: week1 test record
```

提交前检查：

- `Ctrl+B` 0 error、0 warning（至少不要新增 warning）。
- 把 `ringbuf.c` 和 `test_ringbuf.c` 加进 `test/check_c.ps1`，再运行 `powershell -ExecutionPolicy Bypass -File test/check_c.ps1`；没有 host gcc 时至少做 `-fsyntax-only`。
- 没有把 `Debug/`、`*.o`、`*.elf`、`*.map` 提交进去。
- 验收记录写进 `README.md` 或单独的测试记录文件，不要只留在串口助手里。

如果时间不够，按这个顺序砍：

1. 砍 OLED。
2. 砍 SHT30 的 CRC 校验，只保留超时和重试。
3. 砍 10 分钟长测，改成 1 分钟，但要注明。

不要砍：

- UART DMA + IDLE + 环形缓冲。
- ADC 定时器触发 + DMA 双缓冲。
- 超时、错误计数、离线/恢复逻辑。
- 1 kHz 采样率验证。

