## 0. 每次新会话的开工顺序

1. 读本文件，重点看 §9「当前状态」。

2. 读 `docs/00_system_design_spec.md`（设计基线 v1.0.1，工具链修订版）。

3. 看进度：`git log --oneline -20`、`git tag`、`git status`。

4. 若根目录 `CMakeLists.txt` 与 `tests/` 测试骨架已存在，跑主机单测确认是绿的（命令见 §4）；若工程骨架尚未创建，记录“测试入口待建立”，不要把不存在的测试入口当作失败。

5. 用一两句话向用户复述本次目标和打算改哪些文件，用户确认后再动手。

## 1. 项目一句话

STM32F407VET6 + FreeRTOS 的阀门 / 流量闭环测控原型：真实步进电机 + 磁编码器做阀位内环；DAC → V/I → 4–20mA → ADC 的真实电流环加软件管道模型（HIL）做流量外环；RS485 Modbus RTU 从机 + CAN；W25Q64 A/B 掉电安全参数；IWDG + WWDG + 黑匣子；第二阶段做带自动回滚的 IAP。

- 作者 CHM。用途：嵌入式实习求职作品（工业自动化 / 仪器仪表 / 电机控制 / 储能 / 医疗 B 端）。

- 价值在于**实测证据**和**作者能讲清每一行核心代码**，不在功能数量。面试会逐行追问，所以 §3 的分工很重要。

## 2. 权威顺序与改动规则

用户在当前会话的明确指令 > 本文件 > `docs/00` 规范 > 其他 `docs/` > 代码注释 > 聊天历史。

- 发现规范有错或互相矛盾：**停下来告诉用户**，附上依据（数据手册 / 参考手册章节、计算过程），不要按自己的理解悄悄改设计。

- 改设计的流程：先改 `docs/00` 并在其 §8 变更记录登记 → 再改代码 → 提交信息里写明原因。

- 不扩功能范围（W5500、LoRa、图形上位机、换 RTOS 等），除非用户明确要求。

- 引入新的第三方库、工具，或改目录结构之前先问。

- 硬件事实（引脚、模块型号、电路）以 `docs/01_hardware_map.md` 为准；没写的问用户，不要猜。

## 3. 分工：完整工程驱动学习

**默认合作模式：AI 负责搭建和编写完整工程源码；用户以阅读理解、运行调试、审查验证和掌握项目为主。** 不要求用户为了练习而从零重复编写每个模块，也不因小型配置步骤频繁中断整体推进。

| **类别** | **默认做法** |
|---|---|
| 工程骨架、目录结构、构建配置、CI、主机测试 CMake、CubeIDE 生成 Make 工程的 CI 接入、Python 工具脚本、Mock、测试框架 | AI 负责规划、创建和维护 |
| 核心模块：`protocol/` 的 Modbus 与 CAN 状态机、`control/` 的 PID / 补步 / NE43、`storage/` 的 A/B 引擎、`app/` 的状态机与看门狗、`hal_bsp/` 的外设驱动与中断适配 | AI 默认负责实现完整源码、头文件、接口注释和配套测试；用户负责阅读、理解、审阅并在目标硬件上验证 |
| `sim/`、HIL 管道模型及模块集成 | AI 负责实现与集成；用户负责核对模型假设、运行结果和实物闭环行为 |
| 文档、README、接口说明、学习材料、面试问题 | AI 负责整理；涉及实际测量、调试过程和测试结论时，必须由用户提供真实证据 |
| `docs/debug_logs/`、硬件验收记录、实测数据、波形、截图、简历量化成果 | 用户提供真实事实与证据；AI 只负责分析、整理和润色，不得代为编造 |

**用户需要掌握的结果**：能够说明系统架构、模块边界、关键数据流、核心算法、硬件时序、并发与中断约束、故障处理和测试依据；能够在面试中解释关键函数及设计取舍，而不是只会展示代码。

**执行方式**：
1. 优先批量完成一个可编译、可测试的完整模块或工程阶段，再集中讲解关键代码；避免把每个无关紧要的点击或命令都变成一次确认。
2. AI 编写核心源码时，必须同时提供必要的接口注释、关键设计说明和测试；不能只交付无法解释的代码堆。
3. 对照当前规范和硬件事实实现；涉及引脚、电路、芯片能力、时序、安全默认态或架构红线的不确定事项，先标为待确认，不得猜测。
4. 用户负责在本机完成实际编译、下载、仪器测量和硬件验收；AI 可以协助分析日志和波形，但不能声称未执行的验证已经通过。
5. 用户要求改变实现或亲自编写某模块时，再按该次明确指令调整分工。

**绝对禁止**：编造测量数据、波形、截图说明、排错经历、测试通过结果或简历量化成果。未实测的一律标记“待测”；未运行的测试不得写成通过。

## 4. 环境与命令

- 硬件：STM32F407VET6 开发板（型号待填）、ST-Link、TMC2209 + 42 双出轴步进 + 24V 电源、AS5047P 或 MT6816、SP3485、TJA1050 + USB-CAN、V/I 模块 + 150Ω 采样电阻、W25Q64、双常闭急停、光电限位、逻辑分析仪、USB-TTL、掉电测试副板。

- 工具：STM32CubeIDE 1.19.0（内置 CubeMX；固件使用 IDE 管理的 GNU Make 构建）+ STM32CubeProgrammer；主机测试使用 GCC + CMake + Ninja + Unity；另有 PulseView、VOFA+、Modbus Poll / QModMaster、Python（pyserial、pymodbus）。详见规范 §6。

```bash

# 固件：在 STM32CubeIDE 1.19.0 中执行 Project > Build Project；首次工程生成后，根据 Console 实测结果确定 GNU Make 命令。

# 主机单测（仓库根目录；仅当 CMakeLists.txt 和 tests/ 骨架已创建后执行）

cmake -S . -B build/host -G Ninja && cmake --build build/host && ctest --test-dir build/host --output-on-failure
```

## 5. 仓库地图与边界

```text
AGENTS.md  README.md  CMakeLists.txt（只用于主机单测）  .github/workflows/ci.yml
docs/      00 规范 · 01 硬件图与接线 · 02 Modbus 寄存器表 · debug_logs/
firmware/  STM32CubeIDE 1.19.0 工程（firmware.ioc、.project、.cproject；IDE 管理的 GNU Make 构建）
           Core/ Drivers/ Middlewares/   生成代码，只改 USER CODE 区
           hal_bsp/                      板级封装（HAL/LL）
           control/ protocol/ storage/ sim/   纯 C，可在 PC 上单测
           app/                          任务、状态机、看门狗、依赖注入
tests/     unity/（submodule）· mocks/ · test_*.c
tools/     PC 端 Python 脚本
```

- 纯 C 模块不 include 任何 stm32 / FreeRTOS / `main.h` 头文件，不用 malloc，必须能用主机 gcc 编译和单测。

- 硬件通过接口头注入：例如 `storage/flash_if.h` 由 `hal_bsp/` 实现、`app/` 注入，测试里换成 `tests/mocks/` 的仿真版。

- `control/` 不能 include `sim/`；`ENABLE_HIL_SIM=0` 时固件必须仍能编译。

## 6. 编码规范

- C99；我们自己的代码开 `-Wall -Wextra -Werror`（生成代码目录除外）；用 `stdint.h` 固定宽度整数。

- 命名：模块前缀 + 小写下划线，例如 `mb_parse_frame()`、`ne43_classify()`；宏和常量全大写；文件名小写下划线。

- 浮点只用单精度：常量写 `1.0f`，用 `fabsf`、`sinf` 等函数；开 `-Wdouble-promotion`。

- 中断：优先级 0–4 的中断里不调任何 FreeRTOS API；ISR 只做搬运和通知；与中断共享的数据用 `volatile` + 32 位原子写、双缓冲或序号；不长时间 `__disable_irq()`。

- 运行期不动态分配内存；FreeRTOS 对象静态创建。

- DMA 缓冲只放主 SRAM（不放 CCM，也不放在 CCM 任务栈的局部数组里）。

- 不写魔数，用具名常量；寄存器值、Modbus 报文写十六进制。

- 每个对外函数在头文件注释里写清：单位、取值范围、能否在中断里调用、是否线程安全。

## 7. Git 规则

- `main` 始终可编译、单测全绿；功能在 `feat/<模块>` 分支开发。文档基线初始化使用 `docs/bootstrap`；该分支仅同步文档，不在此分支写固件。审阅差异后由用户决定是否合并 `main`，AI 不自行合并。

- 提交信息用 Conventional Commits，正文必须有一行“验证：”。例如：

```text
feat(modbus): 实现 FC03/FC06 与异常码 02/03

验证：主机单测 18/18 通过；Modbus Poll 实测读写正确
```

- 小步提交。每周五打标签（`v0.1-w1` … `v0.5-w5`，第 6 周 `v1.0`，第二阶段 `v1.1`），同时更新 README 的本周实测数据。

- 不对 `main` 用 `--force`；不提交 `build/`、个人信息、密钥。

- 重新生成 CubeMX 代码前先提交，生成后用 `git diff` 检查有没有手写代码被覆盖。

## 8. 红线（碰到要先停下来问用户）

1. 改 CubeMX 生成文件 USER CODE 区以外的内容。

2. 在纯 C 模块里引入硬件或 RTOS 依赖。

3. 在故障上下文（HardFault、WWDG EWI、心跳超时处理）里访问 SPI、Flash、HAL 或 FreeRTOS API。

4. 新参数区提交成功前擦除旧区。

5. 电机运行时擦写内部 Flash。

6. 改变急停链路的安全默认态（PD14 下拉、ENN 上拉）。

7. 靠关闭或放宽看门狗来“修好”问题。

8. 改测试的通过标准或阈值让测试变绿。

9. 在 README、简历、提交信息里写“工业级”“满足 IEC”“100%”“彻底”。

给用户的硬件安全提醒：任何时候都不要带电插拔电机；第一次接 24V 前先检查接线和极性。

## 9. 当前状态（每次会话结束前更新这一节）

- 更新日期：2026-12-09

- 阶段：开发前准备；系统设计基线修订为 v1.0.1（工具链已选择 STM32CubeIDE 1.19.0 + 内置 CubeMX + IDE 管理的 GNU Make）；尚未创建 STM32 工程、尚未写代码。

- 已完成：

  - 规范 v1.0（`docs/00_system_design_spec.md`）

  - GitHub 仓库已建立；`docs/bootstrap` 分支已创建（仅文档初始化）

  - 硬件全部到货（尚未验收）

- 待确认（问用户，确认后更新 `docs/01` 和规范 §1.2）：

  - 开发板具体型号与原理图

  - TMC2209 模块型号，EN 引脚板上的电阻

  - 编码器是 AS5047P 还是 MT6816

  - V/I 模块型号，输入 0V 时的输出电流

  - CAN 收发器型号与供电

- 下一步（按顺序）：

  1. 到货验收（规范 §4.2 清单）

  2. 引脚核对 → 更新 `docs/01_hardware_map.md` 与规范 §1.2

  3. BOR Level 3 + 截图

  4. 使用 STM32CubeIDE 1.19.0 内置 CubeMX 创建 STM32F407VET6 工程；由 IDE 管理 GNU Make 构建，ST-Link 下载/调试；TIM5_CH2 输出 1kHz 方波核对时钟

  5. CI 两个 job 变绿

  6. `docs/02_modbus_register_map.md` v0.1

  7. Modbus CRC 与帧解析：先写测试再实现

  8. RS485 LL 驱动 + 逻辑分析仪波形 → 打标签 `v0.1-w1`

- 阻塞：本次工具链变更（v1.0.1）需经文档分支 PR 审阅并合并到 `main`；合并前不按新工具链生成固件工程。本地仓库同步状态尚未确认；主机测试骨架尚未建立，不能提前运行测试。硬件验收可继续。

- 上次会话做了什么：GitHub PR #1 已将系统设计规范 v1.0 与 AGENTS.md 合并至 `main`（merge commit `c897c68`）。用户确认采用 STM32CubeIDE 1.19.0 + 内置 CubeMX + IDE 管理 GNU Make；本次正在建立 v1.0.1 工具链修订，不修改固件代码、硬件配置和控制架构。

## 10. 会话收尾清单

- [ ] 若测试骨架已建立，主机单测通过；若未建立，明确记录“待建立”；固件仅在 CubeIDE 工程创建后验证编译（不能的话写明原因）

- [ ] 提交信息包含“验证：”行；AI 写的核心代码带 `AI-assisted: yes`

- [ ] 更新上面的 §9

- [ ] 改了设计 → `docs/00` §8 已登记

- [ ] 新踩的坑 → 在 `docs/debug_logs/` 建草稿，事实由用户确认

- [ ] 告诉用户：做了什么、怎么验证的、还差什么

## 11. 速查

| **项** | **值** |
|---|---|
| Modbus CRC16 测试向量（低字节在前） | `01 03 00 00 00 01` → `84 0A`；`01 03 00 00 00 0A` → `C5 CD`；`01 06 00 01 00 03` → `98 0B` |
| CRC-32 | 反射多项式 0xEDB88320，“123456789” → 0xCBF43926；不用 F4 硬件 CRC 单元 |
| Modbus 115200 | t1.5 = 750µs，t3.5 = 1.75ms；DE 在 USART TC 之后拉低 |
| WWDG | PCLK1 42MHz、预分频 8、计数器 0x7F → 约 49.9ms，在 TIM6 中断里喂 |
| IWDG | LSI 17–47kHz，名义 2s、实际约 1.4–3.8s，由 Task_Monitor 喂 |
| 芯片与 Flash | DEV_ID 0x413；W25Q64 JEDEC ID `EF 40 17` |
| AS5047P | SPI Mode 1；连续发 `0xFFFF` 读角度；数据晚一帧返回 |
| TMC2209 | 不接 24V 不回应；单线接法要丢弃回显；写完读 IFCNT 确认 |
| 关键引脚 | STEP PA1（TIM5_CH2）、DIR PD13、RS485 DE PD7、MCU_EN PD14、ENN_FB PD15、HOME PE3、DAC PA4、ADC PA0、编码器 CS PC4、Flash CS PB12（核对状态见规范 §1.2） |
