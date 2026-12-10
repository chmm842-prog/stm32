## 0. 每次新会话的开工顺序

1. 读本文件，重点看 §9「当前状态」。

2. 读 `docs/00_system_design_spec.md`（当前设计基线 v1.0.6，含 W1 Modbus 参数与 RS485 单次守护定时判帧方案）。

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

## 3. 分工：按周完整交付、以源码驱动学习

**默认合作模式：AI 作为本项目的主要实现者，按已确认的 6–8 周路线图批量交付完整周任务；用户以阅读理解、审阅、运行调试和真实硬件验证为主。** 不要求用户为了练习而从零重复编写每个模块，也不把一周工作拆成大量零散的小回合。

| **类别** | **默认做法** |
|---|---|
| 工程骨架、目录结构、构建配置、CI、主机测试 CMake、CubeIDE 工程配置、Python 工具脚本、Mock、测试框架 | AI 负责规划、创建、集成和维护 |
| 核心模块：`protocol/` 的 Modbus 与 CAN 状态机、`control/` 的 PID / 补步 / NE43、`storage/` 的 A/B 引擎、`app/` 的状态机与看门狗、`hal_bsp/` 的外设驱动与中断适配 | AI 默认负责实现完整源码、头文件、接口注释、配置和配套测试；用户负责阅读、理解和审阅 |
| `sim/`、HIL 管道模型、FreeRTOS 任务及模块集成 | AI 负责实现与集成；用户负责核对模型假设、运行结果和实物闭环行为 |
| 文档、README、接口说明、学习材料、面试问题 | AI 负责整理；涉及实际测量、调试过程和测试结论时，必须由用户提供真实证据 |
| `docs/debug_logs/`、硬件验收记录、实测数据、波形、截图、简历量化成果 | 用户提供真实事实与证据；AI 只负责分析、整理和润色，不得代为编造 |

**用户需要掌握的结果**：能够说明系统架构、模块边界、关键数据流、核心算法、硬件时序、并发与中断约束、故障处理和测试依据；能够在面试中解释关键函数及设计取舍，而不是只会展示代码。

**每周批量交付流程**：

1. **周初统一规划**：以定稿路线图和当前仓库状态为依据，核对 `AGENTS.md`、`docs/00_system_design_spec.md`、`docs/01_hardware_map.md`、相关模块文档、Git 状态、提交记录和现有测试；一次性列出本周交付范围、文件/模块、依赖、风险及验收指标。常规实现细节不逐项打断用户确认。
2. **整周任务成套实现**：在一个本周功能分支中，尽量一次性完成本周计划内的软件模块、接口、配置、集成、测试和文档，不只交付孤立函数或半成品文件。允许按合理依赖顺序分批提交，但最终按一个完整周任务验收。
3. **按证据分层验收**：分别报告主机编译/单测、静态分析、STM32 固件构建、下载运行、仪器测量和实物测试。某一层未执行或受硬件阻塞时，明确标记“未执行/待测/阻塞”，不得用主机测试代替固件或硬件验收。
4. **周末集中自检**：检查架构边界、接口契约、错误路径、边界值、并发/中断安全、资源使用、Git diff、格式和测试覆盖；对关键故障路径加入负向测试或故障注入。不得通过降低阈值或放宽标准让测试变绿。
5. **统一交付与讲解**：形成一个可审阅的 PR，更新本周状态和验收清单，说明改了什么、为什么这样设计、如何验证、哪些尚未验证、剩余风险；再集中讲解本周必须掌握的核心源码。是否合并由用户审阅决定。

**执行边界**：

- 在已经确认的设计和本周范围内，AI 可直接完成常规代码、测试、配置及文档工作，不需要每新增一个文件或函数都再次询问。
- 只有遇到设计基线矛盾、硬件事实缺失、引脚/电路/安全默认态变化、架构红线、引入新第三方依赖或扩大项目范围时，必须暂停并向用户说明依据，等待确认。
- 不为赶周计划而虚构完成状态。若硬件、器件到货或用户本地操作成为依赖，AI 先完成不依赖该项的源码和自动化测试，并把实物验收单独列为阻塞项。
- 设计变更仍遵循第 2 节权威顺序：先更新 `docs/00_system_design_spec.md` 并在 §8 登记，再改代码；不得悄悄改变定稿方案。
- 每周使用独立功能分支，保持 `main` 可编译、主机测试全绿；按 Conventional Commits 小步提交，周任务完成后创建 PR。未经用户审阅，不擅自合并。

**绝对禁止**：编造测量数据、波形、截图说明、排错经历、测试通过结果或简历量化成果。未实测的一律标记“待测”；未运行的测试不得写成通过。

## 4. 环境与命令

- 硬件：嘉立创·天空星 STM32F407VET6 青春版核心板，PCB V1.0（型号与版本由用户确认）；名义 HSE 8MHz、LSE 未贴装、Type-C USB、TF 卡座、板载 LED PB2、用户按键 PA0；用户确认无板载 Ethernet PHY，青春版板载 SPI Flash 未贴装。官方资料注明 2×40P 外扩排针和 2×5P 调试排针默认未焊接，实际焊接状态待目视确认。另有 ST-Link、TMC2209 + 42 双出轴步进 + 24V 电源、AS5047P 或 MT6816、SP3485、TJA1050 + USB-CAN、V/I 模块 + 150Ω 采样电阻、外接 W25Q64、双常闭急停、光电限位、逻辑分析仪、USB-TTL、掉电测试副板。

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


## 6.1 每次开发后的强制代码自检

**每次完成一项代码开发或修改后，在提交或交付前必须执行代码自检；不能只以 CI 通过作为完成标准。** 自检由 AI 先执行并报告，用户可以继续审阅。

1. **需求与差异核对**：对照本次目标逐项检查实现；运行 `git diff --check`、`git diff --stat`，并逐段审阅全部变更，不只看新增代码。确认没有无关改动、遗漏文件、误删内容或生成代码被意外覆盖。
2. **逻辑与边界检查**：检查正常路径、错误路径、边界值、空指针、缓冲区长度、数组索引、整数溢出/截断、枚举与状态转换；检查输入校验是否发生在数据使用之前。
3. **安全与实时性检查**：检查故障默认态、停机优先级、故障锁存/清除条件；检查 ISR 是否调用不允许的 API、共享数据是否安全、DMA 缓冲区和内存区域是否符合规范、任务阻塞/临界区是否可能影响实时性。
4. **架构与接口检查**：核对模块职责、依赖方向、头文件接口、单位/范围/线程安全注释；纯 C 模块不得引入硬件或 RTOS 依赖，不得绕过已定义的硬件抽象。
5. **编译与静态检查**：运行适用的严格编译（项目警告按错误处理）；查看全部 warning/error。若目标环境工具链或工程尚未具备，明确记录未执行原因，不得声称通过。
6. **测试与回归**：运行本次相关 Unity 用例及完整主机测试；新增/修复边界行为时，必须有对应正向、反向或边界测试。固件工程生成后再运行 CubeIDE 构建；硬件行为必须由真实测量证据确认。
7. **复核测试有效性**：检查测试是否真正覆盖本次修复，不能通过降低阈值、删除断言、跳过测试或只改测试预期来制造通过结果。
8. **问题闭环与记录**：发现的问题先修复，再重新执行受影响的自检和测试；无法解决的风险、未执行的检查及原因必须列出。提交正文除“验证：”外，增加“自检：”行，概括检查范围和结果。

**自检结论分级**：
- 通过：本次适用的自检项均已执行，测试结果符合预期，没有未处理的高风险问题。
- 有条件通过：存在明确列出的未执行项目或低/中风险遗留项；必须说明原因和后续验证点。
- 不通过：发现未修复的正确性、安全性或构建/测试问题；不得将本次开发标记为完成。

文档-only 改动不要求运行代码测试，但仍须检查差异、链接、术语、版本号和规范一致性，并注明“代码测试不适用”。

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

- 更新日期：2026-12-10
- 阶段：W1 按整周交付模式开发。Modbus 主机侧基础已合并到 main；用户已确认嘉立创·天空星 STM32F407VET6 青春版 PCB V1.0，并于 2026-12-10 批准 HIL ADC 使用 PC0 / ADC1_IN10。设计基线已升级至 v1.0.6；CubeIDE `.ioc` / `.cproject` 已纳入 DMA1 Stream5 IRQ 和 RS485 源码目录；RS485 LL 驱动及主机 Mock 测试源码已添加，但 CubeMX 生成、真实 ARM 目标编译、下载调试和实物验收尚未完成。
- main 基线：`29a8881`（PR #5 合并后）。当前 W1 分支 `feat/w1-firmware-integration` 已包含文档基线 v1.0.5、RS485 LL 驱动、Task_Comm 适配器和 Mock 测试；RS485 驱动与测试代码 head 为 `2e74891`，最新文档 head 为 `a31f006`；已建立 Draft PR #6（待用户审阅），尚未完成 CubeIDE 目标构建和实板验收。
- 已合并的主机基础：CMake / Unity v2.6.1 主机测试骨架及 CI；Modbus RTU CRC16、FC01/03/04/05/06/10 请求解析、正常响应、异常响应、通用 RAM 寄存器访问。首个正式寄存器为 Holding Register `0x0000`（SP，0.01%，范围 0–10000），FC03 可读，FC06/FC10 仅在应用授权下允许单播写入，仅 RAM 保存，广播不能修改 SP；其他设备寄存器地址继续待评审。
- 当前 W1 分支新增：`firmware/protocol/modbus_rtu_rx.c/.h` 提供 256 字节 ADU 上限、t3.5 完帧接口和三槽 SPSC 帧队列；`firmware/app/mb_comm_service.c/.h` 提供 Task_Comm 独占 SP 快照服务和非阻塞 Task_Control 发布回调；`firmware/app/rtos_app.c/.h` 创建四个静态 CMSIS_V2 任务、静态 SP 队列、心跳和 RX 事件通知。Task_Comm 用短临界区包围接收队列的复制/释放，保护优先级 6 ISR 生产者与任务消费者共享的元数据；协议处理与发送位于临界区外。新增 RTOS/CMSIS API mock 编译检查。
- 测试：主机测试 69 项（原 60 项 + 9 项通信任务测试），CTest 6 组。基线 `6816d59` 的 [Push CI](https://github.com/chmm842-prog/stm32/actions/runs/48467841480) 已通过，后续提交以 [Actions](https://github.com/chmm842-prog/stm32/actions) 对应 SHA 为准。CMSIS mock 仅用于主机自检。
- 待评审的实现策略：SP 发布回调若无法将新设定值放入 Task_Control 队列，则本次 Modbus 写不更新服务快照且不发送响应；RTU 接收队列满时丢弃当前整帧直到 t3.5 后恢复；SP 队列深度暂定 4。以上过载策略和队列深度需在周交付 PR 合并前向用户说明并确认。主机收帧器已补 115200 场景下 t1.5 帧内间隔判废和 t3.5 恢复；RS485 LL 源码现已加入：DMA1 Stream5 双字节循环缓冲、HT/TC 逐字节中断、TIM3 1MHz 判帧及 125µs t3.5 边界保护，DMA1 Stream6 TX、USART TC 释放 PD7。逐字节 DMA 约 11520 次/秒，DMA ISR 入口抖动和 CPU 负载仍待实板测量；两个 RX DMA 标志同时挂起时丢弃候选帧并恢复。
- FreeRTOS 初始任务栈分配暂为 Control 512、Comm 512、Storage 384、Monitor 256 个 StackType_t 单位；必须在目标板运行后测量 high-water mark，再按实测调整，当前不是已验收值。
- 设计基线：规范 v1.0.6 已包含 v1.0.5 的 RS485 单次 1875µs 定时修正和 v1.0.4 冻结的 115200 8N1 / 200ms 初始主站超时 / 响应规则，并登记天空星青春版硬件平台、HIL ADC PC0 / ADC1_IN10 和 RS485 字符级 DMA 判帧实现基线。急停回路断线、堵转和驱动故障立即停 STEP、关驱动并锁存。4–20mA 传感器故障默认保持当前阀位，符合 §2.4 的全部条件才允许按位置闭环移动到所配置的工艺安全开度。
- 硬件待确认：开发板型号和 PCB V1.0 已由用户确认；立创官方资料确认天空星青春版 HSE 8MHz、LSE 未贴装、PA0 用户按键、PB2 板载 LED、PD3 TF 检测、PA11/PA12 USB、PA13/PA14 SWD、TF 使用 SDIO、板载 SPI Flash 未贴装、无板载 Ethernet PHY。HIL ADC 引脚变更已由用户确认并写入规范 v1.0.3：PC0 / ADC1_IN10；PA0 保留按键。HSE 晶振丝印、排针实际焊接状态、PC0 模拟信号连通性、其他引脚连通性及 ST-Link DEV_ID 仍待实物确认。其余 TMC2209 模块型号及 EN 电阻、编码器型号、V/I 模块量程与 0V 输入时输出电流、CAN 收发器型号与供电仍待确认。
- 当前硬件文档：`docs/01_hardware_map.md` 已登记天空星青春版 PCB V1.0、板载资源及用户批准的 PC0 / ADC1_IN10 分配；`docs/w1_cubeide_configuration.md` 已更新 CubeIDE、RS485 DMA / TIM3 和启动集成配置。`firmware/firmware.ioc`、`.project`、`.cproject` 和链接脚本已加入本分支；`.cproject` 已将 `hal_bsp/` 纳入源文件并添加 `hal_bsp/rs485` include path；`.ioc` 已启用 DMA1 Stream5 IRQ。CubeMX 生成的 HAL/CMSIS/FreeRTOS 源码仍待本机 CubeIDE 生成。BOR、实测引脚连通性、电气连接、晶振丝印及排针焊接状态仍待实测。
- 下一步（仍按 W1 整周交付）：在本机 STM32CubeIDE 1.19.0 打开 `firmware/firmware.ioc` 并生成代码；检查 `stm32f4xx_it.c` 中 DMA1 Stream5/6、USART2、TIM3 IRQ hooks；真实 ARM GCC 编译 / 链接；ST-Link 下载与时钟/BOR 核验；再用逻辑分析仪测 t1.5/t3.5、DMA ISR 延迟、TX/RX/DE 以及 USART TC 后释放 DE，并用 Modbus Poll / QModMaster 实测。
- 当前配置门槛：本机已有 CubeIDE 1.19.0。原 `.ioc` 导入报告 ADC1 DMA 未绑定、SYS.Debug 和 USART2 参数无效。现已调整映射和枚举，启用 TIM3 OPM、选择 USART2 LL。修订后仅做离线核对，仍需完整导入、生成并检查实际代码。需先准备 STM32Cube FW_F4 V1.28.3，核实 ARM GCC 可启动。
- 本次自检：有条件通过。RS485 portable core 通过 GCC C99 `-Wall -Wextra -Wpedantic -Werror -Wdouble-promotion`、`-fanalyzer` 和 ASan/UBSan；新增 15 个 RS485 Mock 用例，独立本地 CMake / CTest 1/1 通过。STM32F4 register adapter 仅用 API-shape mock 做语法编译，不等于真实 CubeIDE / STM32CubeF4 目标编译。GitHub Actions run `48572775057`（最新 head `5f57de2`）已通过，CTest 12/12；驱动代码 head `8633229` 的 run `48572693442` 也通过。新增 14 个 RS485 Mock 用例；Draft PR #6 已建立，尚未合并。既有基线 CTest 11/11、Unity 78/78 已通过。启动资源失败记录阶段并停在错误处理，复位后才能重试。GCC 静态分析只报告有意的故障停机循环。SP 队列深度 4 及发送 3 次 / 1 tick 间隔 / 3 tick 截止保持原值，待实测验收。CubeMX 生成、目标编译和实板波形仍待验证。

## 10. 会话收尾清单

- [ ] 若测试骨架已建立，主机单测通过；若未建立，明确记录“待建立”；固件仅在 CubeIDE 工程创建后验证编译（不能的话写明原因）

- [ ] 每次代码开发后完成 §6.1 强制代码自检，并记录自检结论

- [ ] 提交信息包含“验证：”和“自检：”行；AI 写的核心代码带 `AI-assisted: yes`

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
| 关键引脚 | STEP PA1（TIM5_CH2）、DIR PD13、RS485 DE PD7、MCU_EN PD14、ENN_FB PD15、HOME PE3、DAC PA4、HIL ADC PC0（ADC1_IN10）、板载按键 PA0、编码器 CS PC4、Flash CS PB12（核对状态见规范 §1.2） |
