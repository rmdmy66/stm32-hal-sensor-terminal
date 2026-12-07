# 第 2 周：FreeRTOS 任务拆分与串口协议

本周在 `project/sensor_terminal2` 第一周工程的基础上继续，不需要重新接线。目标是把 `while (1)` 中的采集、显示和通信逐步迁移到任务中，再接入已有的帧协议和 Python 上位机。每完成一天先编译、下载和验收，保留一个可回退版本。

## 0. 第一周简短回顾

- UART：实现了 DMA 接收、IDLE 事件、环形缓冲及 DMA 发送，主循环负责处理和回显。
- ADC：TIM3 触发 ADC1，DMA 循环采集；每 128 点计算最小值、最大值及平均电压，`bsp_adc_get_avg_mv()` 可供显示使用。
- I2C：读取 SHT30 温湿度，包含 CRC8 校验、重试和错误计数；OLED 显示 ADC 和温湿度。
- 以上是从当前代码归纳的功能；采样率、连续运行和拔插恢复等实测指标，以你自己的测试记录为准。

## 1. 本周完成后能演示什么

1. 采集、处理、通信和显示由 FreeRTOS 任务协作，ADC 仍由定时器硬件触发。
2. 电脑收到二进制数据帧，Python 上位机能解析、记录 CSV 并绘图；心跳命令能收到对应序号的回复。
3. 拔插 SHT30 时，状态和错误计数可观察，其他任务继续工作。
4. 连续运行 10 分钟，记录 ADC 覆盖、队列溢出、串口错误、任务栈余量和堆余量。

本周先完成稳定的数据链；看门狗、长时间运行和更完整的故障恢复按原计划放到第 3 周。

## 2. 整体数据流和分工

```text
TIM3 -> ADC -> DMA 半满/全满中断 -> 采集任务 -> 结果队列 -> 处理任务
                                                     |              |
SHT30 -> I2C -> 传感器任务 --------------------------+              v
                                                        最新数据快照
                                                         /        \
                                                 通信任务        显示任务
                                                    |              |
                                            UART DMA -> PC    I2C -> OLED
```

| 任务 | 初始相对优先级 | 触发方式 | 工作 |
|---|---:|---|---|
| `acq_task` | 高 | ADC 通知 | 及时处理 ADC 半缓冲并发送结果 |
| `sensor_task` | 低 | 每秒执行 | 读取 SHT30，发布温湿度和在线状态 |
| `proc_task` | 中 | 队列等待 | 整理采集结果，更新供通信和显示使用的数据快照 |
| `comm_task` | 中 | 短周期阻塞等待或通知 | 独占 UART 接收解析、发送队列及协议上报 |
| `disp_task` | 低 | 每 200 ms 周期执行 | 读取数据快照，用 OLED 显示 |

优先级只表示相对关系，数值以 CubeMX 的配置和可用优先级范围为准。任务等待事件或调用 `vTaskDelay`/`vTaskDelayUntil`，不要用空转循环霸占 CPU。可先只建前三个任务，稳定后再加显示任务。

ADC 平均值每 128 点更新一次，1 kHz 下约 128 ms；上报即使设置为 50 Hz，也只是重复发送最近的平均值，并非每帧都包含新的 ADC 平均值。

## 3. 每日安排

### 第 1 天：让调度器跑起来

1. 备份或提交当前可用工程；在 CubeMX 的现有 `.ioc` 中启用 FreeRTOS。全周统一使用原生 FreeRTOS API；保留 CubeMX 生成的启动代码和 `USER CODE` 区域。
2. HAL 时基与 RTOS tick 分开：CubeMX 中为 HAL 选择一个未占用的定时器时基，TIM3 已用于 ADC，不能选 TIM3；检查生成的中断和 HAL tick 确实正常递增。
3. 先创建两个周期任务：LED 500 ms 翻转一次，另一个每秒增加一次计数（用调试器观察，或由唯一的 UART 任务输出）。确认任务均会阻塞让出 CPU，不在调度器启动前调用 `vTaskDelay`。
4. 检查 FreeRTOS 堆、任务创建返回值与 `.map` 中 SRAM 使用情况。动态分配时可先尝试 6 KB 堆；它占用 SRAM，动态创建的任务栈也从该堆分配，不能再当作独立空间重复计算。实际数值按结果调整。

验收：两个任务同时运行至少 2 分钟；串口时间间隔正常；工程下载后可重复启动。记录 Flash、静态 RAM 和剩余堆。

### 第 2 天：迁移现有功能

1. 保持外设初始化顺序；先创建同步对象和任务，再启动调度器。避免 `while (1)` 和任务同时调用同一个 BSP 处理函数。
2. `acq_task` 先负责调用 `bsp_adc_poll()`；`sensor_task` 定期读取 SHT30；`comm_task` 独占 `bsp_uart_poll()`、`bsp_uart_echo_poll()` 和 UART 发送。先用短周期阻塞等待验证功能，下一天再改 ADC 通知。
3. 增加 `disp_task`，只从共享快照读取数据并显示；修改 `bsp_adc` 的统计打印，避免采集任务直接向 UART 输出。多个任务不能同时把数据写入当前单生产者 TX 环形缓冲。
4. SHT30 和 OLED 共用 I2C1：两处 HAL I2C 操作及错误恢复都由同一个互斥量保护，获取时设有限等待，失败计数；不要在中断里获取互斥量。当前 `bsp_sht30_read()` 包含 20 ms 的 `HAL_Delay` 和重试，迁移后要改成任务延时或分阶段状态机；若暂时持锁跨等待，记录最大持锁时间并检查显示能否按期运行。互斥量不能在等待期间随意释放给可能重配总线的代码。
5. 不要把整个 I2C 读取过程放入关中断的临界区。短临界区只用于复制共享快照，不能包含打印、I2C、延时或队列等待。

验收：电位器变化、温湿度、OLED、串口同时工作；拔掉传感器时 LED 和 ADC 继续运行，重新接入后记录恢复时间。

### 第 3 天：中断通知、队列和数据所有权

1. ADC 半满/全满回调仅记录事件，并用 `...FromISR` 接口通知采集任务；任务被唤醒后做平均计算。按接口要求处理 `higherPriorityTaskWoken` 和中断退出时的切换。
2. 核对 CubeMX 的 NVIC 优先级与 `FreeRTOSConfig.h`：调用 FreeRTOS `FromISR` API 的中断必须处于允许的优先级范围。Cortex-M 数字越小优先级越高；比较库优先级值与库阈值，避免把未移位的 NVIC 数字直接与移位后的掩码比较。打开 `configASSERT` 并上板检查。
3. 每个半缓冲有 128 点，1 kHz 下 DMA 约 128 ms 后会再次写入该半区。通知或队列里的“半区索引”不拥有那块内存，排队也不能阻止 DMA 覆盖；采集任务必须在复用前完成读取或复制到自己拥有的缓冲区。I2C 操作放到独立的低优先级 `sensor_task`，测量 ADC 最坏处理延迟，超时/事件积压计数并丢弃不可信结果。
4. 采集任务把**已经算好的小结果结构体**按值发送到有界队列，处理任务更新最新快照；队列满时不无限等待，计数并说明丢弃策略。显示和通信读取一致的本地快照后再进行慢操作。

验收：记录最大 ADC 响应时间，明显小于 128 ms；在同时显示和通信时运行 10 分钟，ADC 覆盖和结果队列溢出均为 0。人为延迟采集任务超过 128 ms，确认异常计数变化，移除延迟后恢复。

### 第 4 天：接入协议

1. 把仓库中 `firmware/protocol/frame.c` 和对应头文件加入 CubeIDE 工程和头文件路径；先在 PC 运行已有协议测试，再上板。协议格式、CRC 和字节顺序以 `docs/protocol.md` 为准。
2. `comm_task` 从 `bsp_uart_read()` 取字节，交给流式解析器；先完成 `0x01` 心跳（原序号回复）和 `0x02` 数据上报。按协议逐字段编码小端字节，不直接发送 C 结构体，避免填充和端序问题。
3. 二进制协议模式停止原始回显，并关闭或迁移同一 UART 上的 `printf` 文本；否则文本会混进帧流。全部 UART 写入仍由通信任务负责，其他任务可传消息给它。
4. 检查 `bsp_uart_write()` 返回的实际入队字节数：发送队列空间不足时不能当作完整帧发送成功。实现整帧入队或明确的缓存/重试策略，统计丢帧；DMA 正在发送的缓冲区不能提前复用。
5. 再逐步实现设置上报周期、设备信息及启停。先明确 ACK 格式、超时、重试次数和重复命令的处理，再实现并同步更新协议文档及上位机；不要只在一端私自扩展帧格式。

验收：心跳序号一致；正确帧可解析；分片、粘包和错误 CRC 测试后，下一帧能恢复解析；计数符合预期。

### 第 5 天：接入 Python 上位机

1. 先在电脑运行 `python host/frame_tool.py --self-test` 和 `--demo`，确认协议实现自身通过，再连接实际串口。
2. 使用 `python host/frame_tool.py --port COM5 --baud 115200 --csv capture.csv --plot`，将 `COM5` 改为自己的端口；根据 `host/requirements.txt` 安装依赖。
3. 核对 tick、ADC mV、温湿度、在线标志；旋转电位器并对照 OLED 与曲线。先从较低频率上报，再按需求尝试 50–100 Hz。
4. 115200、8N1 下理论有效传输上限约 11520 字节/秒；12 字节负载的帧共 21 字节，100 帧/秒约 2100 字节/秒，还需给回复和其他通信留余量。

验收：连续收到至少 1000 个上报帧，记录上位机 CRC 错误和序号丢失数，目标均为 0；CSV 可打开、曲线变化与电位器方向一致。拔插 USB 串口后记录是否自动恢复，若不支持，记录重新打开端口的步骤。

### 第 6–7 天：联调、故障与复盘

- 同时进行 ADC、SHT30、OLED 和协议通信，连续运行 10 分钟；采集率目标 1 kHz ±1%，ADC 覆盖、队列溢出、CRC 错误和上报序号丢失目标为 0。
- 拔掉并接回 SHT30，记录离线和恢复所需时间；目标分别为 1 s 内和 2 s 内，达不到时记录实际结果和原因。
- 为各任务记录 `uxTaskGetStackHighWaterMark`，注意返回单位为栈元素而非字节；以实际分配栈深为分母计算剩余比例，目标大于 30%。记录 `xPortGetMinimumEverFreeHeapSize()`、静态 RAM 和 Flash。
- 整理一次任务数据流、一次中断唤醒过程和一个实际遇到的问题。未完成的项目记入第 3 周，不把目标写成已测结果。

## 4. 测试记录模板

| 项目 | 条件与方法 | 目标 | 实际结果 / 日期 |
|---|---|---|---|
| ADC 采样率 | 10 s 采样点数 / 秒 | 1000 Hz ±1% | 待记录 |
| ADC 覆盖 / 队列溢出 | 功能同时运行 10 分钟 | 0 / 0 | 待记录 |
| 上报帧 | 至少 1000 帧，记录 CRC 与序号 | 0 错误 / 0 丢失 | 待记录 |
| 传感器拔插 | 记录离线和恢复时间 | ≤1 s / ≤2 s | 待记录 |
| 栈和堆 | 各任务高水位、最小空闲堆 | 栈余量 >30% | 待记录 |
| USB 串口拔插 | 记录重连操作及恢复结果 | 能恢复通信 | 待记录 |

## 5. 学完后自查

1. 为什么 DMA 的半区索引放进队列后，数据仍然可能被覆盖？
2. 任务通知、队列、互斥量分别解决什么问题？哪些接口可以从中断调用？
3. 为什么 SHT30 与 OLED 的 I2C 访问需要同一个互斥量？为什么不能在临界区里等待 I2C？
4. 128 点均值多久更新一次？50 Hz 上报是否意味着 ADC 有 50 次新的均值？
5. 为什么 UART 文本日志不能随意和二进制帧混发？发送缓冲满时如何知道一帧是否完整入队？

---

## 6. 实验前：先检查第一周工程

### 6.1 文件和接线

打开 `project/sensor_terminal2/sensor_terminal2.ioc`。继续使用第一周的 `PA0`（ADC）、`PA6`（TIM3 测试点）、`PA9/PA10`（串口）、`PB6/PB7`（I2C）、`PC13`（LED）和 `PA1`（按键）。不用新增外设。先保留一份第一周可编译工程，重新生成代码前确认 CubeMX 的 **Keep User Code** 已启用。

建议新增目录 `project/sensor_terminal2/User/app/`，用于自己的任务和数据接口；保留现有 `User/bsp/` 和 `User/common/`。把 `User/app` 加入编译器头文件搜索路径。生成的 `Core/` 文件只在相应 `USER CODE` 区域修改，避免下一次生成时丢失。

### 6.2 先检查当前 UART 实现

阅读 `User/bsp/bsp_uart.c`，当前代码有三处需要在开始协议实验前修正并上板验证：

1. `bsp_uart_poll()` 的发送分支目前调用 `HAL_UARTEx_ReceiveToIdle_DMA()`；发送应调用 `HAL_UART_Transmit_DMA(&huart1, tx_buf, (uint16_t)n)`。否则这一步在启动接收，并不会发送队列数据。
2. HAL 回调名区分大小写：发送完成回调必须叫 `HAL_UART_TxCpltCallback`，错误回调必须叫 `HAL_UART_ErrorCallback`。检查声明和定义一致，避免错误名称变成从未被 HAL 调用的普通函数。
3. TX DMA 启动失败时，现在代码已经从环形缓冲取走 `n` 字节；不能只计数然后假装发送成功。应保留这段数据并在可恢复时重试，或明确记录一次发送丢失；确保重试时 DMA 不会使用已被覆盖的缓冲区。

修复后先恢复第一周回显，用 PC 发送短消息和超过一次 DMA 缓冲长度的消息，逐字节检查。确认波特率、UART DMA 和接收中断都正常，再继续 RTOS。发送、接收、回调都应在调试器断点或计数器中观察到。

## 7. 第 1 天详细实验：创建第一个任务

### 7.1 CubeMX 配置和启动顺序

1. 在 `.ioc` 的 Middleware 中启用 FreeRTOS。CubeMX 版本不同可能显示 CMSIS-RTOS 或 CMSIS-RTOS2；保留生成的包装层启动代码，本手册的自定义任务使用 FreeRTOS 原生 API，不要混用两套队列或互斥量句柄。
2. 在 System Core → SYS 中将 HAL Timebase Source 选为空闲定时器，例如未占用的 TIM2。TIM3 正在提供 1 kHz ADC 触发，不能拿来当 HAL 时间基准。生成后检查 `stm32f1xx_hal_timebase_tim.c`、对应定时器中断及 `HAL_TIM_PeriodElapsedCallback` 中 `HAL_IncTick()` 的连接。
3. 在 FreeRTOS 配置里启用动态分配、互斥量、`INCLUDE_uxTaskGetStackHighWaterMark`；检查 `configTICK_RATE_HZ`，本实验建议 1000 Hz。堆先尝试 6 KB，具体菜单及名称以本机 CubeMX 版本为准。
4. 核对生成代码：外设初始化 → 同步对象和任务创建 → 启动调度器。只启动一次调度器；使用 CubeMX 的 `osKernelStart()` 时不要额外调用 `vTaskStartScheduler()`。生成的默认任务不用时要删除或让它阻塞，不能无限空转。
5. 生成并 Build。打开 Debug 的 Expressions 窗口观察 `HAL_GetTick()` 是否递增；如果未启动调度器或 HAL 延时卡住，先排查时基，再加业务代码。

### 7.2 两个任务的示范

下面展示任务函数的写法，放入 `User/app/app_tasks.c`，并包含 `FreeRTOS.h`、`task.h` 和 `main.h`。GPIO 宏名请与自己生成的 `main.h` 一致。创建任务的位置要位于 RTOS 初始化后、调度器启动前。

```c
static void led_task(void *argument)
{
    (void)argument;
    for (;;) {
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void count_task(void *argument)
{
    (void)argument;
    uint32_t count = 0;
    for (;;) {
        count++;             /* 调试器观察，或通过唯一的 UART 任务上报 */
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

用 `xTaskCreate(led_task, "led", 128, NULL, 1, &led_handle)` 和类似方式创建第二个任务；`128` 是栈深度（FreeRTOS 的栈元素数量，Cortex-M3 通常每个元素 4 字节），不是 128 字节。检查每次创建是否返回 `pdPASS`，失败就停在错误处理并查看堆余量。示例栈大小只适用于简单实验，业务任务按高水位重新测量。

**观察**：LED 每 500 ms 切换一次；`count` 每秒递增；暂停调试器查看任务列表。`vTaskDelay(500)` 的参数是 tick，而 `pdMS_TO_TICKS(500)` 明确将毫秒换算为 tick。相对延时可能累积运行时间误差，需要固定周期时使用 `vTaskDelayUntil()`。

## 8. 第 2 天详细实验：把裸机主循环搬到任务

### 8.1 逐项迁移表

| 现有 `main.c` 内容 | 迁往哪里 | 注意 |
|---|---|---|
| `bsp_uart_poll()`、回显 | `comm_task` | 全工程只有这个任务调用 UART TX 入队 |
| `bsp_adc_poll()` | `acq_task` | 先去掉 `adc_report()` 中的 `printf`，保留统计计算 |
| 每秒 `bsp_sht30_read()` | `sensor_task` | 与 OLED 共用 I2C 互斥量 |
| `bsp_oled_show()` | `disp_task` | 从数据快照读取，调用时获取 I2C 互斥量 |
| LED、按键、诊断打印 | 临时调试任务或后续事件处理 | 二进制协议阶段停用混合文本 |

初始化 BSP 的代码暂时留在调度器启动前；ADC 中断通知版本启用后，先创建接收通知的任务和对象，再启动 ADC/TIM，避免中断早于句柄初始化。迁移一项后删除原 `while` 的对应调用；调度器正常启动后原 `while` 不承担业务。

### 8.2 队列和快照：先理解数据流

新增 `app_data.h`，用一个统一消息区分 ADC 和 SHT30 的更新。下面是结构设计示例，不是把 ADC DMA 缓冲区指针塞进队列：

```c
typedef enum { MSG_ADC, MSG_SHT30 } app_msg_kind_t;
typedef struct {
    app_msg_kind_t kind;
    uint32_t tick_ms;
    uint32_t adc_mv;
    int16_t temp_x100;
    uint16_t hum_x100;
    uint8_t online;
} app_msg_t;

typedef struct {
    uint32_t adc_mv;
    int16_t temp_x100;
    uint16_t hum_x100;
    uint8_t online;
} app_snapshot_t;
```

使用 `xQueueCreate(8, sizeof(app_msg_t))` 创建队列，检查返回值。ADC 和 SHT30 的任务各自填写消息，`xQueueSend(queue, &msg, 0)` 非阻塞发送；失败就增加各自的队列满计数。`proc_task` 用 `xQueueReceive(queue, &msg, portMAX_DELAY)` 阻塞等待，根据 `kind` 只更新相应字段。没有首次有效测量时用有效标志或约定的离线状态，避免把初始化的 0 当作有效温湿度。

处理任务更新、显示和通信任务复制快照时，使用同一把互斥量；拿到锁后只复制结构体并立即释放。不要持有快照锁调用 I2C、UART 或延时，也不要与 I2C 锁嵌套。`volatile` 无法让多个字段组成一致快照。

### 8.3 I2C 互斥量的实际放置

先用 `xSemaphoreCreateMutex()` 建一把总线锁。`sensor_task` 获取该锁后调用 `bsp_sht30_read()`，无论成功失败都释放；`disp_task` 同样先获取锁再调用 `bsp_oled_show()`。使用 `xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(200))` 之类的有限等待，并给获取失败单独计数；200 ms 是起点，需根据最坏重试、OLED 传输时间实测调整。

现有 SHT30 函数在锁内执行 `HAL_Delay(20)` 和最多三次重试：保持 HAL 时基正常时可作为**第一版验证**，但会忙等且占住总线。后续在调度器已运行且仅从任务调用的条件下，把等待替换成 `vTaskDelay(pdMS_TO_TICKS(20))`；测量持锁最坏时间，再考虑将测量拆成发送/等待/读取状态机。分阶段释放锁前需要明确其他 I2C 操作或失败时的 `HAL_I2C_DeInit/Init` 如何与尚未完成的测量协调。不要在调度器启动前或中断内调用任务延时。

## 9. 第 3 天详细实验：ADC 通知和超时检测

### 9.1 为什么不能只排队存半区编号

```text
0 ms             128 ms              256 ms
DMA 写前半区  ->  写后半区         ->  再写前半区
                  前半区完成通知         前半区开始被覆盖
```

前半区完成到再次被写入只有约 128 ms。任务通知只是叫醒任务，不是数据备份；队列积压时保存的编号也不会冻结 DMA 内存。高优先级 `acq_task` 必须尽快检查、处理，输出小结果而不是把 DMA 指针交给较慢的任务。

### 9.2 如何接入现有 BSP

1. 原代码 `HAL_ADC_ConvHalfCpltCallback()` 和 `HAL_ADC_ConvCpltCallback()` 已更新各自事件计数。保留它们，不要再定义第二份同名回调；在其中增加唤醒逻辑。`bsp_adc` 增加注册任务句柄的接口，创建任务后注册，最后才启动 ADC。句柄为空时不要通知。
2. 两个回调都执行 `BaseType_t higher = pdFALSE; vTaskNotifyGiveFromISR(adc_task_handle, &higher); portYIELD_FROM_ISR(higher);`，包含正确的 FreeRTOS 头文件。回调中不要计算平均、打印或等待。
3. `acq_task` 循环使用 `ulTaskNotifyTake(pdTRUE, portMAX_DELAY)` 等待，再调用修改后的 BSP 处理接口。通知只是唤醒信号，实际是否遗漏、哪半区有效仍由 DMA 事件计数/顺序及时间检查决定；不能把通知次数当成永久有效的数据副本。
4. 修改 `bsp_adc_poll()`：对每个完成事件记录时间或序号；处理前、处理后都要验证 DMA 未开始重写这半区。超时、事件积压、处理中发生复用时丢弃结果并增加丢失计数。现有 `overwrite_count` 只检查同一种半满/全满事件是否重复，**不能可靠发现刚开始覆盖或处理途中覆盖**；不能拿它单独证明零丢样本。可结合 DMA 当前写入半区、事件代次和时间戳实现检查，并用故意延迟测试。
5. 每个有效结果生成 `MSG_ADC` 发给处理任务。队列满时计数并丢弃该结果，不阻塞 ADC 处理；最新值什么时候更新、丢弃多少次均应可观察。

### 9.3 NVIC 优先级核对示例

找到 `FreeRTOSConfig.h` 的 `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`。例如它为 5，且 MCU 使用 4 位抢占优先级时，调用 `FromISR` 的 DMA 中断可配置为数值 5–15，不能配置为 0–4；实际以生成配置为准。检查 `DMA1_Channel1_IRQn` 在 CubeMX 和生成的 `HAL_NVIC_SetPriority()` 中一致；HAL 时基中断与 RTOS tick 的关系也要单独核对。打开 `configASSERT`，在非法优先级使用时尽早定位问题。

## 10. 第 4 天详细实验：协议组帧和解析

### 10.1 文件与首个上报包

把仓库 `firmware/protocol/frame.c` 和 `frame.h` 复制到工程的 `User/protocol/` 或以 CubeIDE 链接资源方式加入；确保 `.c` 参与编译、头文件搜索路径正确。只维护一份权威版本，若复制则记录同步方式。

协议数据帧为 `AA 55 | 长度 | 命令 | 序号 | 负载 | CRC低 CRC高 | 0D 0A`，12 字节数据负载依次为 tick `uint32`、ADC mV `int16`、温度 `int16`、湿度 `uint16`、状态 `uint16`，均为小端。SHT30 离线时清除状态 bit0，温湿度可以保留上次值，但上位机必须依据在线位判断有效性。

在 `comm_task` 读取快照后，逐字节构造 payload，例如：

```c
static void put_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put_u32_le(uint8_t *p, uint32_t v)
{
    put_u16_le(p, (uint16_t)v);
    put_u16_le(p + 2, (uint16_t)(v >> 16));
}

/* p[12]、frame_buf[FRAME_OVERHEAD + FRAME_MAX_PAYLOAD]、s 和 seq
 * 由 comm_task 自己持有；以下代码展示一次上报组包。 */
put_u32_le(p, HAL_GetTick());
put_u16_le(p + 4, (uint16_t)s.adc_mv);
put_u16_le(p + 6, (uint16_t)s.temp_x100);
put_u16_le(p + 8, s.hum_x100);
put_u16_le(p + 10, s.online ? 1u : 0u);
size_t n = frame_build(frame_buf, sizeof(frame_buf), 0x02, seq++, p, 12);
/* n != 0 后，将整帧交给下面的原子入队接口。 */
```

使用前引入 `frame.h`、`stdint.h` 和 `stddef.h`；ADC 实际值应为 0–3300 mV，能放入协议的有符号 16 位字段。这里 `tick` 是发送时刻，不代表 ADC 或 SHT30 的采样时刻。

### 10.2 串口发送必须整帧入队

现有 `bsp_uart_write` 允许写入部分字节；直接忽略返回值会在环形缓冲留下半帧。增加 `bsp_uart_write_frame()`：仅由 `comm_task` 调用，先检查 TX 环形缓冲空闲空间是否至少为 `len`，不足就整帧拒绝并计数；足够才一次写入，并检查返回值是否等于 `len`。前提是 TX 只有该任务一个生产者，DMA 侧消费者只会释放空间；如果其他代码也能写 TX，上述检查与写入之间必须用合适的任务级同步保护。不要用长时间关中断来等待空间。

同时保留一个发送中的 DMA 缓冲区直到 `HAL_UART_TxCpltCallback`；启动 DMA 失败后保留待发内容重试或明确丢弃计数。所有现有 `printf`、启动日志及回显都要退出协议串口的数据流；调试改为断点、其他串口或约定的协议帧。

### 10.3 接收和心跳

`comm_task` 初始化一个 `frame_parser_t`，周期调用 `bsp_uart_poll()`，再用 `bsp_uart_read()` 取一批字节，逐个调用 `frame_parser_feed(&parser, byte, &frame)`。返回 `FRAME_EVENT_OK` 后检查命令和负载长度；收到 `0x01` 空负载时，使用 `frame_build` 生成 `cmd=0x01`、相同 `seq` 的空负载回复，再通过整帧接口发送。错误计数可从 parser 读取。

用支持 HEX 发送和接收的串口工具发送 `AA 55 00 01 01 B1 90 0D 0A`，应收到相同帧；分两次发送同一帧也应成功。把 CRC 改错后再发送正确帧，应看到错误计数增加且正确帧能重新解析。当前 `frame_tool.py` 的串口模式主要是接收和显示，不要假设它已经提供命令发送、重传、序号丢失统计或自动重连；这些功能需要自己补充或用串口工具验证。

## 11. 第 5–7 天：测试怎么做

1. **采样率**：记下两个相隔约 10 s 的 `bsp_adc_sample_count()` 与 tick，按 `delta_samples * 1000 / delta_ms` 算 Hz；TIM3 的 PA6 可用逻辑分析仪辅助确认。采样点计数本身不能证明 DMA 内容未被覆盖，还要看第 9 节的丢失检测。
2. **通知延迟**：在 DMA 完成回调记录时间，任务处理完成时记录时间，统计最大差值；如果 tick 分辨率不够，可用硬件计数器辅助。主动让任务晚于 128 ms 执行，验证丢失检测有效。
3. **队列满**：临时让 `proc_task` 缓慢处理，使队列填满；观察发送失败计数增加，其他任务继续运行。恢复后计数停止增长。
4. **1000 帧**：记录数据帧起止序号，按 `(当前序号 - 上一序号) & 0xff` 判断回绕后的间隔；若心跳回复与数据使用不同序号空间，只统计 `cmd=0x02`。当前脚本未必自动汇总，需加统计或离线检查。连续两帧之间丢失恰好 256 的倍数时，仅靠 8 位序号无法发现。
5. **堆和栈**：在调试器分别查看各任务高水位及最小空闲堆，记录单位。编译输出的 RAM 占用通常已经包含静态分配的 FreeRTOS 堆数组，计算总预算时不要重复相加。
6. **拔插**：分别测试 SHT30 和 USB-TTL。记录观察时间、离线/上线和串口重连方法；不要在 PC 程序退出后把它当成已经自动恢复。

完成后可在 Git 中单独提交：先保存能调度和采集的版本，再保存协议联调版本，便于遇到问题时比较。
