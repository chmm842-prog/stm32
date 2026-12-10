# W1 STM32CubeIDE configuration worksheet

Status: **board target identified; configuration worksheet updated; the actual .ioc project is not generated yet.**
Reason: the design currently assigns ADC1_IN0 to PA0, which is also the SkyStar core-board user button. The final ADC pin must be approved before the .ioc is frozen. Physical crystal marking and header soldering also remain to be checked.

## 1. IDE and project type

- IDE: STM32CubeIDE 1.19.0.
- Use the CubeMX configurator integrated into CubeIDE.
- Target MCU: STM32F407VET6, LQFP100; 嘉立创·天空星青春版核心板，PCB V1.0 (user-confirmed).
- Board facts: nominal HSE 8MHz; LSE not populated; Type-C USB device uses PA11/PA12; SWD uses PA13/PA14; TF socket uses SDIO 4-bit and PD3 card detect; onboard user button is PA0; onboard LED is PB2; onboard SPI Flash footprint is not populated; no Ethernet PHY is fitted.
- LCKFB documents the two 40-pin expansion headers and 2×5 debug header as unpopulated on the Youth Edition. Verify actual soldering before attaching external modules.
- Project type: STM32CubeIDE managed project.
- Firmware build: IDE-managed GNU Make.
- Do not create a firmware CMake project. Root CMake remains host-test-only.
- Debug interface: Serial Wire (SWD).
- Generate each enabled peripheral into its own source/header pair.
- Preserve generated-code USER CODE boundaries; review diffs after every regeneration.

## 2. Clock tree (board target known; physical marking check remains)

SkyStar STM32F407VET6 Youth Edition nominal HSE: 8MHz crystal.
- HSE = 8MHz, crystal/ceramic resonator mode (not bypass).
- PLL M=8, N=336, P=2, Q=7.
- SYSCLK / HCLK = 168MHz; APB1 = 42MHz; APB2 = 84MHz.
- APB1 timer clock = 84MHz; APB2 timer clock = 168MHz.
- PLLQ = 48MHz for USB FS.

This is now the configuration target from the user-supplied board identity and
LCKFB documentation. Inspect the actual crystal marking before first download;
if the marking or oscillator circuit differs, stop and recalculate.

## 3. W1 peripheral configuration to apply after pin verification

| Peripheral | Design configuration | Verification state |
|---|---|---|
| SYS | Debug = Serial Wire | Pending CubeIDE generation |
| HAL timebase | TIM7; SysTick reserved for FreeRTOS | Pending CubeIDE generation |
| USART2 | LL driver; 115200 bit/s default, 8N1 default; PA2 TX, PA3 RX (alternate USART2 mapping; board docs list PD5/PD6 as the default board UART2 route) | Pending header continuity check |
| USART2 RX DMA | DMA1 Stream 5, Channel 4, circular mode | Pending CubeIDE generation |
| USART2 TX DMA | DMA1 Stream 6, Channel 4, normal mode | Pending CubeIDE generation |
| RS485 direction | PD7 GPIO output for DE/RE | Pending module polarity / board check |
| RTU gap timer | TIM3 one-pulse; design target 1MHz counter and 1750 counts at 115200 bit/s | Requires confirmed APB1 timer clock |
| USART2 / DMA / TIM3 IRQ | Priority 6 | Must be FreeRTOS syscall-safe |
| FreeRTOS | CMSIS_V2 interface | Pending CubeIDE middleware generation |
| HIL ADC | Existing design PA0 / ADC1_IN0 conflicts with onboard user button; PC0 / ADC1_IN10 is the recommended remap | Blocked on user approval; do not finalize .ioc yet |

## 4. Board-specific pin reservations

- PA0 is connected to the onboard user button. Do not enable the HIL ADC on PA0 unless the button circuit is physically isolated. Recommended alternative is PC0 / ADC1_IN10; this changes the system pin allocation and requires user approval plus a docs/00 §8 entry.
- PB2 is the onboard LED (active high); reserve it for board status only.
- PD3 is the TF-card detect input (active low); do not use it as HOME.
- PC8–PC12 and PD2 are the TF-card SDIO group. Leave SDIO disabled in W1 unless TF storage is explicitly added.
- PA11/PA12 are Type-C USB D−/D+; PA13/PA14 are SWD; PH0/PH1 are HSE. Keep these reserved.
- LSE is not populated; do not select LSE in CubeMX.
- The onboard SPI Flash is not populated on the Youth Edition. The project's external W25Q64 remains a separate module; inspect the reserved footprint routing and external header access.
- No Ethernet PHY is fitted on this core board. Do not import LAN8720 pin reservations from the separate SkyStar foundation/learning baseboard.
- The 2×40P expansion headers and 2×5P debug header are documented as unpopulated; verify / solder before wiring.

## 5. FreeRTOS kernel requirements

- Enable static allocation for RTOS objects.
- Enable stack overflow checking at level 2.
- Enable configASSERT and the malloc-failure hook.
- Enable runtime statistics for later CPU-load measurement.
- Keep SysTick / PendSV at the kernel's lowest interrupt urgency.
- Never call FreeRTOS APIs from priority 0–4 interrupts.
- Place all DMA buffers in main SRAM, never CCM.
- Four application tasks from the system baseline:
  - Task_Control: highest application priority, 10ms periodic.
  - Task_Comm: high priority, event-driven with 50ms timeout.
  - Task_Storage: mid-low priority, queue-driven.
  - Task_Monitor: lowest application priority above Idle, 100ms periodic.
- Static task stacks and queue storage must be sized and then verified by measured
  stack high-water marks after the generated target project exists.

## 6. Current application scaffold

The W1 branch now contains `firmware/app/rtos_app.c/.h`:
- Four CMSIS_V2 tasks with static TCBs and stacks.
- A static SP message queue (initial depth 4; pending review).
- Task_Comm owns the Modbus service and publishes accepted SP updates to Task_Control.
- USART2 IDLE and TIM3 t3.5 ISR entry points feed the portable RTU receiver and notify Task_Comm.
- Task_Comm wraps the bounded frame copy/slot-release operation in a short `taskENTER_CRITICAL()` section so priority-6 producer ISRs cannot interleave with SPSC queue metadata updates; protocol parsing and TX startup remain outside the critical section.
- Task heartbeats are present; watchdog supervision is not implemented in W1.
- Initial stack allocations: Control 512, Comm 512, Storage 384, Monitor 256 StackType_t words. These are provisional until target high-water marks are measured.
- The host CI compiles this layer against API-shape mocks only. This does not verify the actual CubeIDE/CMSIS/FreeRTOS package ABI.

## 7. Code integration order

1. Generate and build the minimal CubeIDE project.
2. Confirm the actual clock tree and download / debug with ST-Link.
3. Add the four static FreeRTOS tasks and heartbeat counters.
4. Add the static SP command queue and connect the portable communication service.
5. Add USART2 DMA + IDLE, TIM3 t3.5, and RS485 DE / DMA / TC driver.
6. Connect the frame receiver to Task_Comm and the SP queue to Task_Control.
7. Capture TX / RX / DE waveforms and run Modbus Poll / QModMaster tests.

Do not mark W1 complete until the CubeIDE build, ST-Link download and real
TX/RX/DE waveform evidence are recorded.
