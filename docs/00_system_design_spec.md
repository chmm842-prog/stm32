# 面向工业场景的智能流体/阀门闭环测控原型（HIL 硬件在环版）

## 系统设计规范 v1.0.1（工具链修订）

| **项** | **内容**                                   |
| ----- | ---------------------------------------- |
| 状态    | **定稿 · 开工基线**（2026-12-09，工具链修订）       |
| 适用范围  | 本仓库全部固件、测试、工具与文档                         |
| 上一版   | v1.0：2026-12-08 定稿，工具链调整见 §8                 |
| 变更规则  | 改设计：先改本文并在 §8 登记，再改代码，提交信息写明原因           |
| 标记    | 【待核】= 依赖实物或原理图核对；【建议】= 推荐默认值，实现时可调，调整后登记 |
| 交接    | AI 与协作者先读仓库根目录 `AGENTS.md`               |

---

## 0 项目定位

- **面向岗位**：工业自动化、仪器仪表、电机控制、储能（BMS/PCS）、医疗 B 端嵌入式。
- **形态**：桌面级测控原型。执行机构、编码器、4–20mA 电流环都是真实硬件，只有“管道流体响应”用独立节拍的离散模型模拟（HIL），让超调量和调节时间能在可控工况下复现。
- **周期**：全职 6–8 周。第 1–6 周核心闭环版（完成即投递）；第 7–8 周第二阶段安全 IAP。
- **硬件**：约 350–450 元，2026-12-08 已全部到货（待验收）。不做 W5500、LoRa。
- **原则**：深度优先于功能数量；每个指标都要有测试条件和原始数据。
- **措辞红线**：不写“工业级”“满足/符合 IEC …”“100%”“彻底”“降维打击”；可以写“参照 IEC 60204-1 停止类别 0 思路”“原型”“实测”。

---

## 1 硬件与系统架构

### 1.1 HIL 闭环链路

```
控制链：
  流量设定 SP ─▶ 外环增量 PID（100ms）─▶ 目标阀位 ─▶ 内环：S 曲线 + 编码器闭环补步（10ms + TIM5 中断）
              ─▶ TMC2209 ─▶ 步进电机（阀杆）─▶ AS5047P / MT6816（SPI1）─▶ 实测阀位 θ_meas

HIL 链：
  θ_meas（Task_Control 每 10ms 发布：32 位原子写 + 序号）
              ─▶ sim/ 管道模型（TIM6，10ms）─▶ DAC ─▶ V/I 模块 ─▶ 4–20mA 环路 ─▶ 150Ω 采样
              ─▶ 1kΩ + 钳位 ─▶ ADC（TIM2 1kHz + DMA）─▶ 滤波 + NE43 诊断 ─▶ PV（流量 %）─▶ 外环

```

- 管道模型只读 Task_Control 发布的**实测**阀位 θ_meas，不读指令值：丢步、堵转会真实反映到流量上。
- TIM6 中断里不访问 SPI1（会和编码器读取冲突）。10ms 的阀位延迟相对 τ = 2s 可以忽略。
- 进阶解耦（可选）：AS5047P 的 ABI 接 TIM1 编码器模式（PE9/PE11），模型直接读计数器，并与 SPI 读数交叉校验；或把模型迁到副板运行，实现控制器与被控对象的物理隔离。
- 模型公式与参数见 §3.1。

### 1.2 引脚与资源分配（STM32F407VET6 / LQFP100）

开发板型号：【待填】　原理图核对：【待核】（结果写进 `docs/01_hardware_map.md`；有改动同步更新本表并在 §8 登记）

| **功能**      | **器件**                         | **外设 / DMA**                                   | **引脚**                               | **要点**                                                               |
| ----------- | ------------------------------ | ---------------------------------------------- | ------------------------------------ | -------------------------------------------------------------------- |
| 主控          | STM32F407VET6                  | 168MHz / 512KB Flash / 128KB 主 SRAM + 64KB CCM | —                                    | 首次连接即用选项字节开 BOR Level 3（约 2.7–2.8V），防止电压下跌期间向 2.7V 以下失效的 W25Q64 写入乱码 |
| 调试          | ST-Link                        | SWD（Debug = Serial Wire）                       | PA13 SWDIO、PA14 SWCLK                | Serial Wire 模式释放 PB3/PB4                                             |
| RS485       | SP3485（DE/RE 引出）               | USART2（LL）+ DMA1_S5 RX / DMA1_S6 TX            | PA2 TX、PA3 RX、PD7 DE/RE              | 不用自动收发模块；总线两端各一个 120Ω（核对模块和适配器跳线，勿重勿漏）；逻辑分析仪只夹 TX/RX/DE              |
| CAN         | TJA1050 + USB-CAN              | CAN1                                           | PD0 RX、PD1 TX                        | 重映射避开 PA11/PA12（留给 USB）；两端各 120Ω；关闭 ABOM；3.3V 电平问题见 §7               |
| 步进脉冲        | TMC2209                        | **TIM5_CH2**（32 位）                             | **PA1** STEP、PD13 DIR                | 84MHz 不分频，ARR 预装载；调试时 DBGMCU 冻结 TIM5                                 |
| 驱动配置        | TMC2209                        | USART6（中断或轮询，无 DMA）                            | PC6 TX（串 1kΩ）、PC7 RX、PE2 DIAG        | PC6 经 1kΩ 后与 PC7 并联接 PDN_UART（单线半双工，要丢弃回显）；模块须引出 PDN_UART 与 DIAG     |
| 编码器         | AS5047P 或 MT6816【待核】+ 径向充磁磁铁   | SPI1，软件 CS，默认轮询                                | PA5 SCK、PA6 MISO、PA7 MOSI、PC4 CS     | 禁用硬件 NSS（PA4 给 DAC）；AS5047P 用 Mode 1，MT6816 用 Mode 3                 |
| 编码器 ABI（可选） | 同上                             | TIM1 编码器模式                                     | PE9 A、PE11 B                         | 供 sim 独立读阀位、与 SPI 交叉校验                                               |
| 回零          | 光电限位开关                         | EXTI3                                          | PE3 HOME_SW                          | 硬件 RC 消抖 + 软件状态确认                                                    |
| 急停          | 双常闭触点按钮 + 逻辑电平 N-MOS（如 AO3400） | GPIO + EXTI15                                  | PD14 MCU_EN、PD15 ENN_FB              | 电路见 §1.4                                                             |
| HIL 输出      | 0–3.3V 转 4–20mA 模块【待核型号】       | DAC1_CH1，TIM6 中断内软件写入（不用 DMA）                  | PA4                                  | 开缓冲时有效输出约 0.2V–3.1V，标定见 §3.2                                         |
| HIL 读回      | 150Ω 0.1% 采样电阻                 | ADC1_IN0，TIM2_TRGO 1kHz 触发 + DMA2_S0 循环        | PA0                                  | 24mA 时采样电压达 3.6V：ADC 前串 1kΩ + 肖特基钳位到 3.3V/GND + 引脚侧对地电容              |
| 外部存储        | W25Q64                         | SPI2，软件 CS；DMA1_S3 RX / DMA1_S4 TX（可选）         | PB13 SCK、PB14 MISO、PB15 MOSI、PB12 CS | 与编码器 SPI1 物理独立，擦写 Flash 不阻塞位置读取                                      |
| 调试波形        | USB-TTL + VOFA+                | USART1 + DMA2_S7 TX                            | PA9 TX、PA10 RX                       | 独立于业务总线，输出阶跃曲线与诊断流                                                   |
| 接地          | —                              | —                                              | —                                    | 24V 功率地与 3.3V 信号地**星形单点连接**（不是电气隔离），抑制斩波电流干扰采样                       |

EXTI 线分配：EXTI2 = PE2（DIAG，如用中断）、EXTI3 = PE3、EXTI15 = PD15。同一条 EXTI 线只能接一个端口。

**引脚核对清单【待核】**（拿到原理图后逐项打勾）：

- [ ] PA0：常见黑色 F407VET6 板接 WK_UP 按键（带下拉电阻，会拉偏采样）→ 冲突则拆下拉电阻，或 ADC 改 PC0（ADC123_IN10）。
- [ ] PA6 / PA7：常见黑色板接 LED → 拆 LED 限流电阻，或 SPI1 改到 PB3/PB4/PB5（先确认板载 SPI Flash 有没有占这组引脚）。
- [ ] PE3：部分板子接了按键 → 确认板上电阻和按键不影响 HOME 输入。
- [ ] 板载以太网 PHY（LAN8720 等）会占 PA1、PA2、PA7、PC1、PC4、PC5、PB11–PB13，冲突很多，需要整体重排。
- [ ] 不插 FSMC 液晶：多数板子的 PD0/PD1/PD7/PD13–PD15/PE7–PE15 只引到液晶排针。
- [ ] HSE 晶振频率（多数为 8MHz）。
- [ ] TMC2209 模块：PDN_UART、DIAG 是否引出；MS1/MS2 决定的 UART 地址；EN 引脚板上有没有上拉或下拉电阻。
- [ ] 编码器模块：3.3V 供电方式（AS5047P 要把 VDD 和 VDD3V3 接在一起）；ABI 是否引出。
- [ ] V/I 模块：输入量程是否 0–3.3V；输入 0V 时输出是不是被固定在 4mA（决定能否输出 4mA 以下，见 §3.2）。
- [ ] RS485 模块 DE、RE 是否引出；CAN 模块的供电电压。

### 1.3 定时器、DMA 与时钟

| **定时器**     | **用途**           | **配置【建议】**                                                                                                  |
| ----------- | ---------------- | ----------------------------------------------------------------------------------------------------------- |
| TIM5（32 位）  | STEP 脉冲          | APB1 定时器时钟 84MHz，PSC=0；ARR = 84MHz / f_step − 1（200Hz → 419999，20kHz → 4199）；PWM 模式 + ARR/CCR 预装载；更新中断优先级 1 |
| TIM6        | HIL 节拍 10ms      | PSC=8399、ARR=99；sim 一拍 + 写 DAC + WWDG 喂狗；优先级 3                                                              |
| TIM2        | ADC 触发 1kHz      | PSC=83、ARR=999，TRGO = 更新事件；不开中断                                                                             |
| TIM3        | Modbus t3.5 单次定时 | PSC=83（1MHz），单脉冲 1750 计数；优先级 6                                                                              |
| TIM7        | HAL 时基           | SysTick 留给 FreeRTOS                                                                                         |
| TIM1        | 可选：ABI 编码器模式     | —                                                                                                           |
| TIM4、TIM8 等 | 空闲               | TIM4 已释放（v0.9 用作 STEP）                                                                                      |

| **DMA**           | **用途**           | **说明**                                         |
| ----------------- | ---------------- | ---------------------------------------------- |
| DMA1_S5 / S6（Ch4） | USART2 RX / TX   | RX 循环 + IDLE，不开 RX DMA 中断；TX 开传输完成中断           |
| DMA2_S0（Ch0）      | ADC1             | 循环，10 点缓冲，不开中断                                 |
| DMA2_S7（Ch4）      | USART1 TX        | VOFA+                                          |
| DMA1_S3 / S4（Ch0） | SPI2 RX / TX（可选） | W25Q64                                         |
| DMA2_S2 / S3（Ch3） | SPI1 RX / TX（可选） | **不能用 DMA2_S0**（已被 ADC1 占用）；默认轮询即可，读一次角度约 10µs |
| 无                 | DAC1             | 不用 DMA：DAC1 的 DMA 请求在 DMA1_S5，与 USART2_RX 冲突   |

时钟【建议】：HSE 8MHz【待核】→ PLL（M=8，N=336，P=2，Q=7）→ SYSCLK 168MHz；APB1 42MHz（定时器 84MHz）；APB2 84MHz（定时器 168MHz）；USB 48MHz。

### 1.4 硬件急停（参照 IEC 60204-1 停止类别 0 思路，单通道演示版）

面试说明：本电路参照停止类别 0 设计，是单通道桌面演示；真实工业安全设备需要双通道冗余和经过认证的安全继电器 / STO。

- **硬切断路径**：TMC2209 的 ENN（高电平禁用）经上拉电阻接 3.3V；ENN 经急停常闭触点与 MCU 控制的 N-MOS 串联接地。拍下急停、急停线断开、MCU 关断 MOS，任一发生都会让 ENN 变高、驱动立即关断。
- **安全默认态**：N-MOS 栅极（PD14）对地 10kΩ 下拉，MCU 复位、未初始化或程序跑飞时驱动默认关断。
- **状态回读**（二选一，实现前在 `docs/01` 写明选了哪种）：
  - A：急停第二组常闭触点专供 MCU 读取（PD15）；
  - B：PD15 直接回读 ENN 电平；PD14 已置高而 ENN 仍为高 → 判定急停触发或线路断线。
- **软件动作**：EXTI15（优先级 6）里立即停 TIM5 计数（一次寄存器写），并通知 Task_Control 进入 FAULT（ESTOP）。复位条件：急停已释放 + 回读正常 + 上位机复位命令。
- 驱动关断后电机没有保持力矩，阀位可能被外力改变；复位后先用编码器确认位置再恢复运行。

### 1.5 掉电测试台架

- 副板（任意 MCU）控制**高边**开关（P-MOS，由 NPN 或 N-MOS 驱动栅极）切主板 **5V 正极**。不要切地线：电流会从 USB-485、逻辑分析仪的地线绕回去。
- 流程：主板开始写参数时拉高一个“写入中”GPIO → 副板随机延时 0 \~ 1.2 × 实测写入总时长（先用逻辑分析仪量出擦除 + 编程耗时）→ 断电 ≥ 1s → 上电 → 主板经串口上报读出的版本号和 CRC → 副板 / PC 记录 → 自动循环 ≥ 500 次。
- 有效断电判定：主板上电后读 RCC_CSR，BORRSTF = 1 才计入（证明电压确实跌破 BOR 阈值）。
- 防反向供电：测试时拔掉 ST-Link 和接 MCU 串口的 USB-TTL（信号线会通过 IO 保护二极管给 MCU 供电，板子其实没真断电）；必须保留的信号线串 10kΩ，并共地。
- 通过标准：每次上电读出的只能是“上一次已提交版本”或“本次新版本”；出现第三种状态即失败，保留原始数据写进 `docs/debug_logs/`。

---

## 2 软件架构

### 2.1 目录与编译隔离

```
valve-hil-controller/
├── AGENTS.md                      # AI / 协作者交接说明（每次会话先读）
├── README.md                      # 简介 + 每周实测数据
├── CMakeLists.txt                 # 只用于主机单测：编译 firmware/ 下的纯 C 模块 + tests/
├── .github/workflows/ci.yml       # host-tests（gcc + Unity）与 firmware-build（arm-none-eabi-gcc）
├── docs/
│   ├── 00_system_design_spec.md   # 本规范
│   ├── 01_hardware_map.md         # 原理图、接线表、引脚核对、BOR 截图、BOM、到货验收记录
│   ├── 02_modbus_register_map.md  # 寄存器手册（地址 / 读写 / 单位 / 倍率 / 范围 / 默认值）
│   └── debug_logs/                # 真实排错记录
├── firmware/                      # STM32CubeIDE 1.19.0 工程根（内置 CubeMX；IDE 管理的 GNU Make 构建）
│   ├── firmware.ioc
│   ├── .project、.cproject       # CubeIDE 工程元数据
│   ├── STM32F407XX_FLASH.ld       # 链接脚本（含 .noinit_ccm）；由生成工程核对实际文件名
│   ├── Core/ Drivers/ Middlewares/  # 即 v0.9 的 drivers/ 层：生成代码，只改 USER CODE 区
│   ├── hal_bsp/                   # 板级封装（HAL/LL），实现各模块的 *_if.h 接口
│   ├── control/                   # [纯C] 外环增量 PID、内环补步与 S 曲线规划、NE43
│   ├── protocol/                  # [纯C] Modbus RTU、CAN 编解码与 Bus-Off 状态机、TMC2209 帧与 CRC8
│   ├── storage/                   # [纯C] A/B 双区引擎、CRC32、黑匣子结构与校验
│   ├── sim/                       # [纯C][ENABLE_HIL_SIM] 管道模型
│   └── app/                       # FreeRTOS 任务、状态机、任务看门狗、故障协调、依赖注入
├── tests/
│   ├── unity/                     # git submodule：ThrowTheSwitch/Unity
│   ├── mocks/                     # mock_nor_flash（只能 1→0，擦/写中断留乱码）等
│   ├── test_modbus.c
│   ├── test_control_namur.c
│   └── test_ab_storage.c
└── tools/                         # PC 端 Python：Modbus 压测、掉电台架、日志解析

```

规则：

1. **纯 C 模块**（control/ protocol/ storage/ sim/）：C99；只用标准头（stdint.h、stdbool.h、stddef.h、string.h、math.h）；禁止 include `stm32f4xx*.h`、`main.h`、`FreeRTOS.h`、`cmsis_os*.h`；不用 malloc；状态放在实例结构体里由 init 函数初始化，不藏全局变量，方便单测。
2. **硬件经接口注入**：例如 `storage/flash_if.h` 定义读 / 写 / 擦函数指针结构体，`hal_bsp/bsp_w25q64.c` 实现真机版，`tests/mocks/mock_nor_flash.c` 实现仿真版，`app/` 初始化时注入。
3. **依赖方向**：app → control / protocol / storage / sim / hal_bsp；hal_bsp → Core / Drivers。禁止反向依赖，纯 C 模块之间不互相 include。
4. **control/ 不知道 sim/ 的存在**：控制器只看到 ADC 读数和编码器角度。`ENABLE_HIL_SIM=0` 时 sim/ 整个不参与编译，固件必须仍能编译通过。
5. **hal_bsp/** 只做硬件封装，不写业务判断。
6. **生成代码**：使用 CubeIDE 1.19.0 内置 CubeMX；只改 USER CODE BEGIN/END 之间；勾选“每个外设生成单独的 .c/.h”；重新生成前先提交，生成后用 `git diff` 检查 `.project`、`.cproject`、链接脚本和手写代码有没有被覆盖。固件由 CubeIDE 管理的 GNU Make 构建，不在 firmware/ 下创建 CMake 工程。

### 2.2 内存分区

| **区域**      | **地址 / 大小**        | **放什么**                                             | **禁止**                                          |
| ----------- | ------------------ | --------------------------------------------------- | ----------------------------------------------- |
| 内部 Flash    | 0x08000000 / 512KB | 阶段 1：整片给 App；阶段 2：S0–S1 Boot，S2–S7 App（§3.7）        | 电机运行时擦写（单 Bank，擦除期间 CPU 取指停顿）                   |
| 主 SRAM      | 0x20000000 / 128KB | 全部 DMA 缓冲、FreeRTOS 堆、常规全局变量；MSP 栈从顶端 0x20020000 向下长 | —                                               |
| CCM RAM     | 0x10000000 / 64KB  | `.noinit_ccm`（黑匣子 256B，NOLOAD）；纯 CPU 计算数据；可放任务栈     | 任何 DMA 缓冲（DMA 访问不到 CCM）；放在 CCM 栈上的局部数组也不能交给 DMA |
| Backup SRAM | 0x40024000 / 4KB   | 暂不用                                                 | 掉电保持需要 VBAT                                     |
| RTC 备份寄存器   | 20 × 32 位          | 阶段 2 试运行计数                                          | 掉电保持同样需要 VBAT                                   |

链接脚本增加（若生成的脚本里没有 CCMRAM 区域，先在 MEMORY 中加 `CCMRAM (xrw) : ORIGIN = 0x10000000, LENGTH = 64K`）：

```
/* NOLOAD：启动代码不拷贝、不清零，复位后内容保留 */
.noinit_ccm (NOLOAD) :
{
  . = ALIGN(4);
  KEEP(*(.noinit_ccm))
  . = ALIGN(4);
} >CCMRAM

```

```
__attribute__((section(".noinit_ccm"))) blackbox_t g_blackbox;

```

浮点：硬件单精度（`-mfpu=fpv4-sp-d16 -mfloat-abi=hard`）；常量写 `1.0f`，用 `fabsf`、`sinf` 等单精度函数，开 `-Wdouble-promotion`；printf 不打印浮点（newlib-nano 需 `-u _printf_float`，体积大），VOFA+ 用 JustFloat 二进制帧（float 小端 + 帧尾 `00 00 80 7F`）。

### 2.3 中断与任务

NVIC 分组 4（4 位抢占、0 位子优先级）；`configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5`（CubeMX 默认）。数值越小越优先。

| **优先级**      | **来源**                             | **周期** | **职责**                                       | **约束**                                                       |
| ------------ | ---------------------------------- | ------ | -------------------------------------------- | ------------------------------------------------------------ |
| 0            | WWDG EWI                           | 异常时    | 只写黑匣子快照（已有有效快照则不覆盖）                          | 0–4 级禁用任何 FreeRTOS API（含 FromISR）；taskENTER_CRITICAL 也屏蔽不了它们 |
| 1            | TIM5 更新（STEP）                      | 随步频    | 计步、装入下一个 ARR                                 | 与任务共享数据：32 位原子写、双缓冲，或短暂 NVIC_DisableIRQ(TIM5_IRQn)           |
| 3            | TIM6_DAC                           | 10ms   | sim 一拍 → 写 DAC → 检查 Task_Monitor 心跳 → 喂 WWDG | 不碰 SPI；Monitor 心跳 500ms 未更新：写快照 MONITOR_STARVED 并停止喂狗        |
| 无中断          | ADC1 + DMA2_S0                     | 1kHz   | TIM2_TRGO 触发，DMA 循环搬运                        | Task_Control 每 10ms 对缓冲求均值                                   |
| 6            | USART2 IDLE/TC、DMA1_S6、TIM3、EXTI15 | 事件     | Modbus 收发、t3.5 判帧、急停回读                       | 只做搬运和通知（FromISR），不做耗时处理                                      |
| 7            | CAN1 RX0/SCE、EXTI3、EXTI2           | 事件     | CAN 收发与错误、回零、DIAG                            | 同上                                                           |
| 8–9          | USART6、SPI2 DMA（可选）、DMA2_S7        | 事件     | TMC2209、W25Q64、VOFA+                         | 同上                                                           |
| 保持 CubeMX 默认 | TIM7                               | 1ms    | HAL 时基                                       | 任何 ISR 内不调用带超时等待的 HAL 函数                                     |
| 15           | SysTick、PendSV                     | —      | FreeRTOS 内核                                  | —                                                            |

| **任务**       | **优先级**     | **周期**               | **职责**                                                                        | **心跳期限【建议】**                        |
| ------------ | ----------- | -------------------- | ----------------------------------------------------------------------------- | ----------------------------------- |
| Task_Control | 最高          | 10ms，vTaskDelayUntil | ADC 均值 + NE43；读编码器并发布 θ_meas；内环补步与堵转判定；每 10 拍跑一次外环 PID；状态机；填 VOFA+ 双缓冲并启动 DMA | 50ms                                |
| Task_Comm    | 高           | 事件触发，等待带 50ms 超时     | Modbus 与 CAN；写参数先回复，再投递落盘队列；超时醒来报活、发 CAN 周期帧                                  | 200ms                               |
| Task_Storage | 中低          | 队列触发                 | W25Q64 参数与故障日志；维护状态 IDLE / SAVING / SAVED / FAILED                            | 空闲 1s；忙时上报“忙 + 截止时间”（扇区擦除最长约 400ms） |
| Task_Monitor | 最低（高于 Idle） | 100ms                | 检查各任务心跳与栈水位，全部正常才喂 IWDG；更新自身心跳（供 TIM6 检查）；故障告警映射                              | 由 TIM6 检查，500ms                     |

全局规则：

- Task_Control 发现堵转、断线、急停时当场停脉冲、关驱动、锁存故障，不等 Task_Monitor。
- 任务优先级按周期越短越高（速率单调）；不设 2ms 采样任务，采样交给 TIM2 + DMA 硬件完成（这属于速率单调配置问题，不是互斥锁引起的“优先级倒置”）。
- 不长时间 `__disable_irq()`：PRIMASK 关中断期间 EWI 也进不去（§3.6 盲区）。
- 任务与队列静态创建（`configSUPPORT_STATIC_ALLOCATION=1`）；打开 `configCHECK_FOR_STACK_OVERFLOW=2`、`configASSERT`、malloc 失败钩子、运行时间统计（测 CPU 负载）。
- 用 `traceTASK_SWITCHED_IN()` 把当前任务编号写进一个全局变量；故障上下文只读这个变量，不调用任何 FreeRTOS API。
- 调试时 DBGMCU 冻结 IWDG、WWDG、TIM5、TIM6：否则一打断点就复位，而且断点停住时 TIM5 仍按当前频率输出脉冲，电机会一直转。

### 2.4 状态机与故障码【建议】

状态：BOOT → HOMING → IDLE ⇄ MANUAL / AUTO；任意状态 → FAULT；另有 MAINTAIN（标定、升级）和 IDLE_RESTRICTED（参数双区都无效）。

- BOOT：读复位原因、加载参数、自检；参数正常 → HOMING，双区都无效 → IDLE_RESTRICTED。
- HOMING 成功 → IDLE；超时或超行程 → FAULT（HOME_FAIL）。
- AUTO 中传感器故障 → 切出闭环、去安全位 → FAULT（SENSOR\_\*）。
- FAULT → IDLE：故障条件消失 + 上位机复位命令（ESTOP 还要求急停释放且回读正常）。

| **代码** | **名称**             | **触发**                                | **动作**                    |
| ------ | ------------------ | ------------------------------------- | ------------------------- |
| 0x01   | ESTOP              | 急停或线路断开（回读）                           | 硬件已断驱动；停 TIM5             |
| 0x02   | MOTOR_STALL        | 跟随误差超过堵转阈值持续 N ms                     | 停发脉冲、关驱动                  |
| 0x03   | SENSOR_LOW         | 电流 ≤ 3.6mA 持续 200ms                   | 切出闭环、去安全位                 |
| 0x04   | SENSOR_HIGH        | 电流 ≥ 21.0mA 持续 200ms                  | 同上                        |
| 0x05   | HOME_FAIL          | 回零超时或超行程                              | 停止运动                      |
| 0x06   | DRIVER_FAULT       | TMC2209 GSTAT / DRV_STATUS 报错（过温、短路等） | 关驱动                       |
| 0x07   | CAN_OFFLINE        | Bus-Off 恢复次数超限                        | 告警，不影响本地控制                |
| 0x10   | TASK_HEARTBEAT     | 任务心跳超时                                | 写快照、停喂 IWDG               |
| 0x11   | MONITOR_STARVED    | TIM6 发现 Monitor 心跳超时                  | 写快照、停喂 WWDG               |
| 0x12   | WWDG_EARLY         | WWDG EWI                              | 无更早快照时写快照                 |
| 0x13   | HARDFAULT          | HardFault 等异常                         | 写快照、复位                    |
| 告警位    | PARAM_DEFAULT_WARN | A/B 双区都无效                             | 加载默认参数，锁在 IDLE_RESTRICTED |

---

## 3 核心模块规范

### 3.1 双环运动控制与 HIL 模型

**单位与行程【建议】**

- 阀位在固件内部统一用 int32 微步计数；对外（Modbus / CAN / VOFA+）用 0.01% 或 0.1°。
- 1/16 微步：3200 微步/圈；AS5047P 14 位：16384 计数/圈，1 微步 = 5.12 计数。
- 行程默认 0–90°（四分之一圈阀，800 微步）；0% = 全关 = 回零点。行程可配置；改成多圈时要在软件里累计编码器圈数。
- 编码器差分要处理跨 0 点：两次读数之差折算到 [−8192, 8191]。

**S 曲线与 TIM5**

- PWM 模式，CCR2 固定约 2µs 脉宽；ARR 与 CCR 都开预装载，新周期在下一次更新事件生效，不会产生毛刺。
- 每次更新中断对应一个脉冲：计步并装入下一个 ARR。
- 先做梯形加减速（D. Austin 实时递推法，中断内只做少量运算），验证后升级 S 型：由 Task_Control 预先算好分段速度表，中断只取下一个 ARR。
- 最高步频以实测为准，先以 20kHz 为上限。
- 用一个空闲 GPIO 在中断进出时翻转，逻辑分析仪测中断最坏耗时和脉冲周期抖动（第 2 周验收数据）。

**内环：编码器闭环补步（Task_Control 每 10ms）**

- 误差 e = 指令位置（已发出的微步）− 实测位置（编码器换算成微步）。
- |e| ≤ 死区（例 ±2 微步）：不动作。
- 死区 < |e| < 堵转阈值：限速追加补偿步，记录补步次数。
- |e| ≥ 堵转阈值且持续 N ms（例 100ms）：Task_Control 当场停发脉冲、PD14 拉低关驱动、锁存 MOTOR_STALL。
- 回零：低速向关方向找 HOME → 回退 → 更低速再找一次 → 记录编码器零点偏置。

**外环：流量增量 PID**

- 周期 100ms【建议】（Task_Control 每 10 拍执行一次）。
- Δu(k) = Kp·[e(k) − e(k−1)] + Ki·e(k) + Kd·[e(k) − 2e(k−1) + e(k−2)]（Ki 已含采样周期）；u(k) = 限幅[u(k−1) + Δu(k)]，范围 0–100%。
- 抗饱和与阀门限速补偿：目标阀位变化率限幅；实际阀位跟不上（|u(k−1) − θ_meas| 超过窗口）时冻结同方向增量。
- 手动 → 自动无扰切换：切换瞬间令 u(k−1) = 当前实测阀位。
- NE43 判定传感器故障：切出闭环，去安全位（参数可配：保持当前位或指定开度）。

**管道模型（sim/，ENABLE_HIL_SIM）**

- G(s) = K·e^(−θs) / (τs + 1)，Ts = 10ms，由 TIM6 中断推进。
- 纯滞后：环形数组，d = round(θ / Ts)；θ 上限 2.5s → 256 点 float 缓冲【建议】。
- 惯性：y(k) = y(k−1) + α·[K·u(k−d) − y(k−1)]，α = Ts / (τ + Ts)。
- 阀门特性 u = f(阀位)：默认线性，可选等百分比（可调比 R = 50）【建议】。
- 输入只用 θ_meas；序号连续 3 拍没变 → 保持上一输出并置 SIM_INPUT_STALE。
- 输出 0–100% → 4–20mA → 用标定参数换算成 DAC 码值。
- τ、θ、K 经 Modbus 在线修改：Task_Comm 写影子参数并递增序号，TIM6 在下一拍整体切换（TIM6 是优先级 3，taskENTER_CRITICAL 屏蔽不了它，不能直接改正在用的参数）。
- 故障注入（测 NE43）：线圈命令让模型输出固定电流，如 3.5 / 3.7 / 20.7 / 21.5mA（受 V/I 模块能力限制，见 §3.2）。
- 验收工况：τ = 2s、θ = 0.5s、30% → 60% 阶跃，记录超调量和调节时间。

**StallGuard4 对比实验**

- 接通 TMC2209 UART 与 DIAG，在同一组低速工况（例 30 / 60 / 120 / 300 rpm）下对比编码器跟随误差法和 StallGuard4 的检出率与检出时间，做成表格。
- StallGuard4 只在 StealthChop 下工作，需要设置 TCOOLTHRS 让它在目标速度区间生效；SG_RESULT ≤ 2 × SGTHRS 时 DIAG 输出高；低速时本来就不可靠，这正是对比的意义。

### 3.2 NAMUR NE43 诊断与标定

| **电流区间**                | **状态**      | **处理**                                             |
| ----------------------- | ----------- | -------------------------------------------------- |
| 4.0–20.0mA              | 正常测量        | 线性映射到 0–100% 工程量                                   |
| 3.8–4.0mA / 20.0–20.5mA | 欠量程 / 超量程   | 读数仍有效，按 0% / 100% 钳位显示并置量程提示位                      |
| 3.6–3.8mA / 20.5–21.0mA | 过渡回差区       | 保持上一稳定状态，防止临界点抖动误报                                 |
| ≤ 3.6mA 或 ≥ 21.0mA      | 故障（断线 / 短路） | 去抖 200ms 确认后触发 SENSOR_LOW / SENSOR_HIGH，切出闭环并停到安全位 |

- 故障条件清除：回到 3.8–20.5mA 并持续 1s【建议】，之后仍需复位命令。
- 两点线性标定：用万用表电流档实测 4mA、20mA 两点的 ADC 原始值，系数存参数区。12 位 ADC + 150Ω 时 1 LSB 约 5.4µA。
- 可选：用 VREFINT（ADC1_IN17，出厂校准值 VREFIN_CAL 位于 0x1FFF7A2A）补偿 VDDA 波动。
- 输出侧（模型充当变送器）：DAC 开缓冲只能输出约 0.2V–3.1V。标定 V/I 模块时让 4mA、20mA 对应的 DAC 电压都离开两端，给 3.6mA 以下和 21mA 以上留余量。若 V/I 模块输入 0V 时输出被固定在 4mA，4mA 以下的边界只能用单元测试 + 断开环路（0mA）验证，并在报告里写明。
- 单元测试必须覆盖 3.6 / 3.8 / 4.0 / 20.0 / 20.5 / 21.0mA 每个边界两侧、回差、去抖计时。

### 3.3 RS485 Modbus RTU 从机

- **物理层**：默认 115200 8N1、站号 1【建议】，站号、波特率、校验可配置。Modbus 规范要求无校验时用 2 个停止位，实际设备多用 8N1，这一点写进寄存器手册。
- **判帧**：USART2 LL + DMA1_S5 循环接收；IDLE 中断只当“候选帧尾”，再用 TIM3 单次定时补足 t3.5，超时前又来数据则继续收。波特率大于 19200 时按规范固定 t1.5 = 750µs、t3.5 = 1.75ms；≤ 19200 时按每字符 11 位计算。
- **发送**：拉高 DE → DMA1_S6 发送 → DMA 完成后打开 USART TC 中断 → TC（最后一个停止位发完）后再拉低 DE。用逻辑分析仪截图留档。
- 如果改用 HAL 的 `HAL_UARTEx_ReceiveToIdle_DMA`：它在 DMA 半传输时也会回调，要用 `HAL_UARTEx_GetRxEventType()` 区分，不能把半帧当整帧处理。
- **功能码**：01、03、04、05、06、10；**异常码**：01（不支持的功能码）、02（地址越界）、03（数量或值非法）。
- **边界**：01 数量 1–2000；03/04 数量 1–125；10 数量 1–123 且字节数 = 2 × 数量；05 的值只能是 FF00 或 0000；广播（站号 0）执行写操作但不回复；站号不符或 CRC 错误直接丢弃、不回复；帧最长 256 字节；残帧、两帧粘连都要正确处理。
- **寄存器表**（`docs/02`）：协议地址从 0 开始；16 位大端；32 位值占两个寄存器，高字在前；工程量用整数 + 倍率（例：流量 0.01%，电流 0.001mA）。
- **写参数**：校验范围 → 更新 RAM → 立即回复 → 投递 Task_Storage。合并写入（例：最多每 5s 落盘一次）【建议】；设定值这类会被频繁写的量默认不落盘（W25Q64 每扇区约 10 万次擦写，上位机每 100ms 写一次就落一次盘的话，几个小时就能写坏）。
- **指标**：电机以最高步频运行（可用 MAINTAIN 模式连续转动）时，从请求最后一个字节结束到响应第一个字节开始的延迟，逻辑分析仪采样 ≥ 1000 帧，统计 P50 / P99 / 最大值。

### 3.4 CAN 与软件 Bus-Off 恢复

- 500kbit/s【建议】：APB1 42MHz，预分频 6，BS1 = 11tq，BS2 = 2tq，SJW = 1tq → 每位 14tq，采样点约 85.7%。
- 报文（自定义，借鉴 CANopen 的 ID 分配习惯，不宣称兼容 CANopen）【建议】：0x180 + 站号 状态帧 100ms（PV、阀位、状态、故障码）；0x200 + 站号 命令帧（模式、设定值）；0x700 + 站号 心跳 1s。
- 硬件过滤器只放行本站命令帧和广播 ID，降低中断负载。
- 关闭 ABOM，由软件接管：检测到 Bus-Off 后按退避时间等待（例 100ms、200ms、400ms…上限 5s），每次等待结束让 bxCAN 进入再退出初始化模式，硬件随后监测到 128 次连续 11 个隐性位才重新上线；连续失败达到上限（例 5 次）锁定为 CAN_OFFLINE 并告警，不再自动重试，等上位机命令。
- 测试：短接 CANH/CANL 制造 Bus-Off，记录退避时序、自愈和超限锁定。注意：只拔掉总线（没有其他节点应答）只会产生 ACK 错误，节点停在错误被动，进不了 Bus-Off。

### 3.5 A/B 双区掉电安全存储

参数 A、B 各占 W25Q64 的一个 4KB 扇区（地址见 §3.7 表）。

| **偏移**           | **字段**                         | **说明**                                   |
| ---------------- | ------------------------------ | ---------------------------------------- |
| 0x000            | magic（u32）= 0x5A5AA5A5         | —                                        |
| 0x004            | layout_ver（u16）+ body_len（u16） | 结构版本，用于固件升级后的参数迁移                        |
| 0x008            | seq（u32）                       | 单调递增；回绕比较：`(int32_t)(a - b) > 0` 表示 a 更新 |
| 0x00C            | body                           | 参数体                                      |
| 0x00C + body_len | crc32（u32）                     | 覆盖 magic 到 body 末尾                       |
| 0xFFC            | commit（u32）= 0x00000000        | 最后单独一次编程写入；读到其他任何值都视为未提交                 |

写入事务：

1. 目标区 = 当前最新有效区之外的那一个。
2. 擦除目标扇区（典型约 45ms，最长约 400ms）。
3. 按 256B 页边界分段写入头 + 参数体 + CRC32（W25Q64 页编程跨页会回卷覆盖本页开头）。
4. 读回校验。
5. 写 commit，再读回确认。
6. 新区提交成功前，绝不擦除旧区。

上电加载：

- 两区分别校验 magic、layout_ver、body_len、CRC32、commit。
- 两区都有效 → 取 seq 更新的；只有一个有效 → 用它；都无效 → 加载编译固化的出厂安全默认参数，置 PARAM_DEFAULT_WARN，锁在 IDLE_RESTRICTED，等上位机重新下发标定参数。
- layout_ver 较旧 → 迁移后按新版本写入。

验证：

- **Mock NOR**（`tests/mocks/`）：擦除 = 整扇区置 0xFF；编程只能 1→0（新值 = 旧值 AND 写入值）；页编程跨 256B 回卷与真芯片一致。掉电注入：擦除被打断 → 扇区内留下随机的非 0xFF 字节；编程被打断 → 当前字节只清掉了部分该清的位。
- **穷举**：对一次完整保存流程中的每一个断电点各测一次，记录断电点总数（简历里的 x）；再加 ≥ 500 次随机断电。
- **真板**：§1.5 台架 ≥ 500 次。
- **通过标准**：每次上电读出的只能是上一次已提交版本或本次新版本，不能出现第三种状态，也不能因为本次断电退回默认参数。
- CRC32 用标准 CRC-32（反射多项式 0xEDB88320，初值和末异或 0xFFFFFFFF），“123456789” → 0xCBF43926；主机与目标用同一份纯 C 查表实现。F4 的硬件 CRC 单元算法不同（不反射、无末异或、按 32 位字输入），不要混用。

### 3.6 双看门狗与黑匣子

| **项**  | **IWDG**                                     | **WWDG**                                    |
| ------ | -------------------------------------------- | ------------------------------------------- |
| 时钟     | LSI（17–47kHz，典型 32kHz）                       | PCLK1 42MHz                                 |
| 配置【建议】 | 预分频 64、重装 1000 → 名义 2s（按 LSI 偏差实际约 1.4–3.8s） | 预分频 8、计数器 0x7F、不设窗口 → 约 49.9ms              |
| 谁喂     | Task_Monitor：所有任务心跳都在期限内才喂                   | TIM6 中断（10ms）：Task_Monitor 心跳在 500ms 内更新过才喂 |
| 抓什么    | 任务死锁、任务卡死、时钟失效                               | 高优先级任务或中断长期霸占 CPU、TIM6 停摆                   |
| 预警     | 无                                            | EWI：计数到 0x40 时触发，约 0.78ms 后复位；优先级 0         |

- **盲区**：用 `__disable_irq()`（PRIMASK）关掉所有中断后卡死时，EWI 也进不去，只会复位、留不下现场。所以代码里禁止长时间关总中断，规范里也不宣称能抓这种情况。
- **快照内容**（`.noinit_ccm`，256B）：magic、结构版本、故障码、任务编号、PC、LR、xPSR、CFSR、HFSR、MMFAR、BFAR、tick、状态机状态、CRC32。
- **写快照的地方**：
  - HardFault：汇编入口按 EXC_RETURN（LR）bit2 判断用 MSP 还是 PSP，从栈帧取 PC / LR / xPSR，读 SCB 的 CFSR / HFSR / MMFAR / BFAR，写快照后 `NVIC_SystemReset()`。
  - WWDG EWI：已有有效快照（更早的根因）就不覆盖；否则写 WWDG_EARLY + 被打断处的 PC，然后不喂狗、等复位。
  - TIM6 发现 Monitor 饿死：写 MONITOR_STARVED + 当前任务编号，停喂 WWDG。
  - Task_Monitor 发现任务心跳超时：写 TASK_HEARTBEAT + 超时任务编号，停喂 IWDG。
- **故障上下文禁止**访问 SPI、Flash、HAL、FreeRTOS API；只写 RAM、算 CRC32（微秒级）。
- **上电**：先读 RCC_CSR 记录复位原因（IWDG / WWDG / 软件 / BOR / 引脚等），再写 RMVF 清标志，防止多次复位原因叠加；校验快照 magic + CRC32，有效则投递 Task_Storage 写入 W25Q64 故障日志区，确认写入后清除 magic。冷启动时 CCM 内容随机，靠 magic + CRC 排除误判。

### 3.7 【第二阶段】基于 W25Q64 的安全 IAP 与自动回滚

| **内部 Flash 区** | **扇区** | **起始地址**   | **大小**                        |
| -------------- | ------ | ---------- | ----------------------------- |
| Bootloader     | S0–S1  | 0x08000000 | 32KB（16KB × 2）                |
| App            | S2–S7  | 0x08008000 | 480KB（16 + 16 + 64 + 128 × 3） |

| **W25Q64 区【建议】** | **起始地址** | **大小** |
| ---------------- | -------- | ------ |
| 参数 A             | 0x000000 | 4KB    |
| 参数 B             | 0x001000 | 4KB    |
| 预留               | 0x002000 | 56KB   |
| 故障日志（环形）         | 0x010000 | 64KB   |
| 下载区              | 0x100000 | 512KB  |
| 旧固件备份区           | 0x180000 | 512KB  |
| 升级元数据            | 0x200000 | 4KB    |

- App 链接地址改为 0x08008000，SystemInit 中把 VTOR 指向 0x08008000。
- 只允许在 IDLE / MAINTAIN 且阀门已回到安全位时发起升级；下载内容只写 W25Q64 下载区，不碰内部 Flash（避开单 Bank 擦写时 CPU 停顿 1–2 秒）。整包 CRC32 校验通过后写元数据，复位进 Bootloader。
- Bootloader：备份当前 App 到备份区 → 擦写内部 App 区 → 校验 → 标记 TRIAL、试运行计数清零 → 跳转（关中断、停 SysTick、复位用过的外设、设 MSP、跳 Reset_Handler）。
- Bootloader 自己开 IWDG，超时大于单个 128KB 扇区的最慢擦除时间（秒级，见数据手册），或在扇区之间喂狗。
- 试运行与回滚（参考 MCUboot 思路）：计数存 RTC 备份寄存器（复位不丢，断电需 VBAT）或 W25Q64；新固件自检通过后主动写 CONFIRMED；未确认就重启超过 N 次（例 3 次）→ Bootloader 从备份区恢复旧版。
- 安全边界：CRC32 防误码，不防恶意篡改；量产防篡改需要非对称签名校验（如 ECDSA / Ed25519）。面试时主动说明这个取舍。
- 验收：下载中断、刷写中途断电、刷入故意死机的固件，三种场景都能自动回到可用版本。

---

## 4 进度与验收

### 4.1 周计划

| **周** | **核心内容**                                                                         | **验收（周末可演示）**                                                                | **标签**  |
| ----- | -------------------------------------------------------------------------------- | ---------------------------------------------------------------------------- | ------- |
| 1     | 到货验收、引脚核对、BOR Level 3；CubeIDE 1.19.0 内置 CubeMX + GNU Make 工程点亮与 ST-Link 调试；主机测试/CI 骨架；纯 C Modbus + RS485 LL 驱动 | 主机 CI 绿标；固件由 CubeIDE 成功编译、下载；TX/RX/DE 波形证明 TC 后才拉低 DE；单测覆盖错 CRC、残帧、错站号、广播帧 | v0.1-w1 |
| 2     | TIM5 S 曲线（先梯形）、回零、编码器闭环补步与堵转、硬件急停、TMC2209 串口与 StallGuard4 对比                     | 脉冲周期抖动实测；AS5047P vs StallGuard4 低速堵转对比表；拍急停 / 拔线即断力并被 MCU 检出                 | v0.2-w2 |
| 3     | 4–20mA HIL 硬件闭环、TIM6 管道模型、NE43、外环增量 PID                                          | VOFA+ 录制标注 τ/θ 的 30%→60% 阶跃曲线；3.6 / 3.8 / 4.0 / 20.0 / 20.5 / 21.0mA 边界与回差测试 | v0.3-w3 |
| 4     | W25Q64 A/B 双区、双看门狗、`.noinit_ccm` 黑匣子                                             | Mock 全断电点穷举通过；真板随机断电 ≥ 500 次满足“仅旧版或新版”；故意死锁 / HardFault 后读回快照                | v0.4-w4 |
| 5     | CAN 周期上报 + Bus-Off 退避；全状态机；电机全速通信压测                                              | 电机全速 + 115200bps 下 Modbus P99；CANH/CANL 短接后退避自愈与超限锁定                         | v0.5-w5 |
| 6     | 核心版收口：寄存器手册、3–5 篇排错录、一镜到底视频、简历                                                   | 达到投递标准，开始投递                                                                  | v1.0    |
| 7–8   | 第二阶段：Bootloader、试运行确认、自动回滚                                                       | 下载中断、刷写中途断电、刷入死机固件三种场景都能回滚                                                   | v1.1    |

### 4.2 第 1 周：到货验收（约半天，有问题当场退换）

- [ ] ST-Link 连上读到芯片 DEV_ID 0x413；顺手设 BOR Level 3 并截图存进 `docs/01`。
- [ ] 24V 电源空载输出电压。
- [ ] 电机：万用表找出两组线圈（同组两根线之间电阻只有几欧姆）。
- [ ] USB-TTL、USB-485、USB-CAN 都能被电脑识别；USB-TTL 的 TX、RX 短接做回环。
- [ ] V/I 模块：用电位器从 3.3V 分压当输入、串电流表，确认输出范围能覆盖 3.6–21mA，做不到的部分记下来。
- [ ] 急停：两组常闭触点通断正常。
- [ ] 逻辑分析仪：PulseView 能抓到 USB-TTL 发出的串口数据并正确解码。
- [ ] 编码器模块：3.3V 配置、ABI 是否引出。

### 4.3 第 1 周：点亮顺序（每一步留截图或数据）

1. 上电前用万用表量 3.3V、5V 对地有没有短路；24V 先不接。
2. STM32CubeIDE 1.19.0 内置 CubeMX：HSE → 168MHz；Debug = Serial Wire；HAL 时基 = TIM7；FreeRTOS（CMSIS_V2）；Toolchain / IDE = STM32CubeIDE（IDE 管理的 GNU Make）；每个外设单独 .c/.h。
3. 在 STM32CubeIDE 中 Build Project、ST-Link 下载与单步调试，点亮 LED。
4. 让 TIM5_CH2（PA1，此时不接驱动）输出 1kHz 方波，用逻辑分析仪量频率核对时钟（不用 MCO：分频后的频率对 24MHz 逻辑分析仪仍然太高，量不准）。
5. USART1 → VOFA+ 收到数据。
6. FreeRTOS 建好 4 个空任务，每个带心跳计数；打开栈溢出检查和 configASSERT。
7. CI 两个 job 变绿。
8. RS485 LL 驱动 + Modbus Poll 读写 + 逻辑分析仪抓 TX/DE 波形 → 打标签 `v0.1-w1`。

---

## 5 交付物与求职适配

1. **可追溯 GitHub 仓库**：按周留存真实提交、CI 绿标、架构与接线图、`docs/02` 寄存器手册、全部实测图表和原始数据。
2. **3–5 篇真实排错录**（`docs/debug_logs/`）：按“现象 → 假设 → 逻辑分析仪 / 示波器 / 寄存器取证 → 根因 → 修复 → 回归验证”记录开发中真实踩到的坑。严禁编造。
3. **1–2 分钟一镜到底视频**：上电回零 → 改目标流量看阶跃响应 → 捏住电机轴看补步与堵转停机 → 拔掉 4–20mA 线报断线 → 拍急停瞬间断力 → 写参数后断电重启恢复。
4. **简历话术模板**（x 填实测值，所有指标带测试条件；禁用“100% / 彻底 / 降维打击”）：
   - **内外双环测控与 HIL 验证**：设计步进阀位内环（S 型加减速 + AS5047P 闭环补步与堵转保护，低速堵转 x ms 内停发脉冲并关断驱动，并与 TMC2209 StallGuard4 做实测对比）与流量增量 PID 外环；搭建 4–20mA 电流环 + 独立节拍一阶滞后管道模型实现硬件在环测试，在 τ=2s、θ=0.5s、30%→60% 阶跃工况下超调 x%、调节时间 x s；按 NAMUR NE43 实现 4–20mA 量程 / 回差 / 断线分级诊断。
   - **工业双总线通信**：基于 STM32 LL 库实现 DMA + IDLE + 3.5T + TC 方向切换的 Modbus RTU 从机，后台异步落盘避免 Flash 擦除阻塞通信，电机全速运行时 115200bps 下 99% 报文响应延迟 < x ms；实现 CAN 通信与软件 Bus-Off 退避恢复。
   - **掉电安全存储与故障溯源**：设计 W25Q64 A/B 双区事务存储（递增版本号 + CRC32 + 尾部提交标记）并开启 BOR Level 3；PC 端仿真 NOR Flash 物理特性穷举测试全部 x 个断电点，真板自动随机断电 x 次（≥ 500 次）均只恢复到有效旧版或新版；结合 IWDG / WWDG 与 .noinit RAM 实现 HardFault / 死锁现场保留与上电异步落盘。

---

## 6 开发环境（STM32CubeIDE 1.19.0）

- **主力 IDE：STM32CubeIDE 1.19.0**。该版本内置 STM32CubeMX，用于 MCU 引脚、时钟和外设配置及初始化代码生成；固件编写、编译、下载和调试统一在 CubeIDE 完成。
- **固件构建方式：CubeIDE 管理的 GNU Make（Managed Build）**。创建 MCU 工程时使用 STM32CubeIDE 工程类型；不选择 CMake，不在 `firmware/` 下维护 `CMakeLists.txt`、`CMakePresets.json` 或 `cmake/`。
- 安装与工具：
  - STM32CubeIDE 1.19.0（包含内置 CubeMX、ARM GNU 工具链和 IDE 的 Make 构建/调试集成）；
  - STM32CubeProgrammer（图形界面：读取芯片信息、配置/核验 BOR、必要时独立烧录）；
  - 主机单测工具：本机 GCC、CMake、Ninja、Unity；CMake 只用于仓库根目录的 PC 主机测试；
  - 其他：PulseView（逻辑分析仪，fx2lafw 驱动）、VOFA+、Modbus Poll 或 QModMaster、Python 3 + pyserial + pymodbus。
- ST-Link 是克隆版时，如果 CubeIDE 内置 ST-LINK GDB Server 不认或要求升级固件，先记录错误信息，再评估 OpenOCD（`interface/stlink.cfg` + `target/stm32f4x.cfg`）；不擅自更换调试链路。
- **固件编译/调试**：在 CubeIDE 导入/打开 `firmware/` 工程，执行 `Project > Build Project`；下载与单步调试使用 IDE 的 Debug 配置和 ST-Link。构建成功后记录 Console 中实际调用的工具链和构建命令。
- **命令行与 CI**：只有在首个 CubeIDE 工程生成并实测后，才确定可复现的 GNU Make 命令及 `firmware-build` CI 步骤；不预先猜测 `Debug/` 子目录或 Makefile 路径。CI 的 `host-tests` 使用根目录 CMake + GCC + Unity；`firmware-build` 使用仓库内经验证的 CubeIDE 生成 Make 构建入口与固定版本 ARM GCC / GNU Make。

```bash
# 固件：先在 STM32CubeIDE 1.19.0 中 Project > Build Project；
# 命令行构建方式待首个工程生成后，根据实际 Makefile / Console 命令固化。

# 主机单测（仓库根目录；仅当 CMakeLists.txt 和 tests/ 测试骨架创建后执行）
cmake -S . -B build/host -G Ninja
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

- 在工程骨架尚未创建前，不运行固件构建或主机单测命令，也不把“测试入口尚不存在”报告为代码测试失败；如未初始化，明确记录“待建立”。

---

## 7 常见坑速查

**TMC2209**

- 不接 VM（24V）时 UART 不回应（芯片内部逻辑靠 VM 供电）。
- 1kΩ 单线接法：MCU 会收到自己发出的字节，先丢掉回显再解析。
- 写帧 8 字节：0x05、从机地址（MS1/MS2 决定，0–3）、寄存器地址 + 0x80（最高位置 1 表示写）、4 字节数据（高字节在前）、CRC8。读请求 4 字节：0x05、地址、寄存器、CRC8；回复 8 字节，其中地址字节为 0xFF。
- CRC8 多项式 x^8 + x^2 + x + 1，按数据手册里的逐位算法计算（每个字节从最低位开始移入）。
- GCONF（0x00）：pdn_disable = 1（用 UART 时必须设）、mstep_reg_select = 1（微步由 CHOPCONF.MRES 决定）。
- 写完读 IFCNT（0x02），确认计数加了 1。VM 掉电再上电后寄存器恢复默认、GSTAT.reset = 1，需要重新配置。
- 带电插拔电机会烧驱动；VM 端并 ≥ 100µF 电解电容。

**编码器**

- AS5047P：SPI Mode 1，16 位帧，bit15 偶校验，bit14 读写位；数据晚一帧返回；连续发 0xFFFF 就是读 ANGLECOM（0x3FFF）；响应的 bit14 是错误标志，读 ERRFL（0x0001）清除；SCK ≤ 10MHz；两帧之间 CS 高电平 ≥ 350ns。
- MT6816：SPI Mode 3；角度在寄存器 0x03 / 0x04（14 位角度 + 无磁告警位 + 校验位），以手册为准。

**STM32F407**

- DEV_ID 0x413；BOR 出厂默认关闭。
- PA4 是 SPI1 硬件 NSS 的复用脚，所以 SPI1 用软件 CS。
- CCM 不能给 DMA 用；同一条 EXTI 线只能接一个端口。
- CubeMX 重新生成会覆盖 USER CODE 区以外的内容。
- 断点停住时定时器默认继续运行，要用 DBGMCU 冻结 TIM5。
- 硬件 CRC 单元 ≠ 标准 CRC-32。

**W25Q64**

- JEDEC ID `EF 40 17`；每次写或擦之前发写使能（0x06）；轮询状态寄存器 1 的 BUSY 位。
- 4KB 扇区擦除（0x20）典型约 45ms、最长约 400ms；页编程（0x02）不能跨 256B 页；每扇区约 10 万次擦写；供电下限 2.7V。

**CAN**

- TJA1050 是 5V 器件，规格书里 TXD 高电平门限是 0.7 × VCC（约 3.5V），3.3V MCU 直接驱动属于超规格使用（多数情况能用）；出现间歇性发送失败就换 SN65HVD230 或 TJA1051T/3。PD0 是 5V 容忍引脚，可以接 5V 的 RXD 输出（以数据手册引脚表为准）。
- 只有一个节点时只会产生 ACK 错误，进不了 Bus-Off。

**Modbus / 串口**

- CRC16 低字节在前。测试向量：`01 03 00 00 00 01` → `84 0A`；`01 03 00 00 00 0A` → `C5 CD`；`01 06 00 01 00 03` → `98 0B`。
- 115200 时 t1.5 = 750µs、t3.5 = 1.75ms；DE 在 USART TC 之后才拉低。
- 逻辑分析仪只夹逻辑电平（TX/RX/DE），不要直接夹 485 的 A/B 线。
- PulseView 自带 UART、Modbus、SPI、CAN 解码器。

---

## 8 变更记录

**v1.0（2026-12-08）相对 v0.9**

1. 步进脉冲：TIM4_CH1 / PD12 → TIM5_CH2 / PA1（32 位，84MHz 不分频）。16 位定时器无法同时满足低速回零和高速分辨率。
2. WWDG：喂狗从 Task_Monitor 移到 TIM6 10ms 中断，并检查 Monitor 心跳（PCLK1 42MHz 时 WWDG 最长约 49.9ms，100ms 周期的任务喂不上）；EWI 优先级 2 → 0（否则打断不了优先级 1 的 TIM5）；删除“可捕获关中断卡死”（PRIMASK 关中断时 EWI 也进不去）；调试时 DBGMCU 冻结看门狗。
3. 黑匣子：主 SRAM 末尾的 .noinit → CCM 里的 `.noinit_ccm`（主 SRAM 末尾就是 MSP 栈顶 0x20020000，会被栈踩坏）。
4. 管道模型的阀位来源：明确为 Task_Control 发布的编码器实测角度（32 位 + 序号），TIM6 中断不访问 SPI1；可选 ABI → TIM1。
5. 定时器与 DMA 表补全：SPI1 如用 DMA 只能用 DMA2_S2/S3；DAC 不用 DMA（与 USART2_RX 冲突）；TIM3 做 t3.5 定时；TIM7 做 HAL 时基。
6. 引脚表增加【待核】清单：开发板型号和原理图还没核对。
7. 掉电台架：明确高边切 5V+、测试时拔 ST-Link / USB-TTL、保留的信号线串 10kΩ、以 RCC_CSR.BORRSTF 判定有效断电、随机延时范围。
8. 目录：firmware/drivers/ → CubeMX 生成的 Core/ Drivers/ Middlewares/；新增 [AGENTS.md](http://agents.md/)、tools/、tests/unity/。
9. 新增：§2.4 状态机与故障码、§6 开发环境（VS Code + CubeMX CMake + CubeCLT）、§7 常见坑速查。
10. Modbus：增加合并落盘、设定值默认不落盘（防止写坏 W25Q64）；注明 8N1 与规范的差异。
11. 简历话术：“x ms 内硬件停机” → “x ms 内停发脉冲并关断驱动”（堵转由软件判定，不是硬件直接切断）。
12. 第 1 周：“硬件采购” → “到货验收 + 引脚核对 + 工具链点亮”；统一每周标签命名。

**v1.0.1（2026-12-09）相对 v1.0：工具链修订（不改变 MCU、引脚、控制算法、通信、存储、安全架构）**

13. 按用户明确选择，开发环境统一为已安装的 STM32CubeIDE 1.19.0：使用其内置 CubeMX 配置/生成代码，固件采用 IDE 管理的 GNU Make 构建；不再要求独立 STM32CubeMX、VS Code 或 STM32CubeCLT。
14. CMake 保留为仓库根目录 PC 主机单元测试构建系统（GCC + Unity）；固件目录不使用 CMake Presets，不再要求 firmware/ 下的 CMakeLists.txt / cmake/。
15. 固件首次生成后，必须实测 CubeIDE 的 Build、ST-Link 下载/调试及 Console 中的 Make/GCC 命令；之后才固化命令行构建和 firmware-build CI，未验证前不得宣称 CI 固件构建已就绪。