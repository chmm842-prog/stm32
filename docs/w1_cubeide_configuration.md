# W1 STM32CubeIDE configuration worksheet

Status: **configuration values prepared; the actual .ioc project is not generated yet.**
Reason: development-board model, schematic and HSE frequency are still unverified.

## 1. IDE and project type

- IDE: STM32CubeIDE 1.19.0.
- Use the CubeMX configurator integrated into CubeIDE.
- Target MCU: STM32F407VET6 (LQFP100 design target; verify actual chip first).
- Project type: STM32CubeIDE managed project.
- Firmware build: IDE-managed GNU Make.
- Do not create a firmware CMake project. Root CMake remains host-test-only.
- Debug interface: Serial Wire (SWD).
- Generate each enabled peripheral into its own source/header pair.
- Preserve generated-code USER CODE boundaries; review diffs after every regeneration.

## 2. Clock tree (do not finalize before board verification)

Design target: SYSCLK 168MHz, AHB 168MHz, APB1 42MHz, APB2 84MHz.
Candidate only: HSE 8MHz, PLL M=8, N=336, P=2, Q=7.
Read the actual crystal marking / schematic first. If it differs, recompute the
PLL configuration and review timer clocks before enabling the peripherals below.

## 3. W1 peripheral configuration to apply after pin verification

| Peripheral | Design configuration | Verification state |
|---|---|---|
| SYS | Debug = Serial Wire | Pending CubeIDE generation |
| HAL timebase | TIM7; SysTick reserved for FreeRTOS | Pending CubeIDE generation |
| USART2 | LL driver; 115200 bit/s default, 8N1 default; PA2 TX, PA3 RX | Pins pending board check |
| USART2 RX DMA | DMA1 Stream 5, Channel 4, circular mode | Pending CubeIDE generation |
| USART2 TX DMA | DMA1 Stream 6, Channel 4, normal mode | Pending CubeIDE generation |
| RS485 direction | PD7 GPIO output for DE/RE | Pending module polarity / board check |
| RTU gap timer | TIM3 one-pulse; design target 1MHz counter and 1750 counts at 115200 bit/s | Requires confirmed APB1 timer clock |
| USART2 / DMA / TIM3 IRQ | Priority 6 | Must be FreeRTOS syscall-safe |
| FreeRTOS | CMSIS_V2 interface | Pending CubeIDE middleware generation |

## 4. FreeRTOS kernel requirements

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

## 5. Current application scaffold

The W1 branch now contains `firmware/app/rtos_app.c/.h`:
- Four CMSIS_V2 tasks with static TCBs and stacks.
- A static SP message queue (initial depth 4; pending review).
- Task_Comm owns the Modbus service and publishes accepted SP updates to Task_Control.
- USART2 IDLE and TIM3 t3.5 ISR entry points feed the portable RTU receiver and notify Task_Comm.
- Task_Comm wraps the bounded frame copy/slot-release operation in a short `taskENTER_CRITICAL()` section so priority-6 producer ISRs cannot interleave with SPSC queue metadata updates; protocol parsing and TX startup remain outside the critical section.
- Task heartbeats are present; watchdog supervision is not implemented in W1.
- Initial stack allocations: Control 512, Comm 512, Storage 384, Monitor 256 StackType_t words. These are provisional until target high-water marks are measured.
- The host CI compiles this layer against API-shape mocks only. This does not verify the actual CubeIDE/CMSIS/FreeRTOS package ABI.

## 6. Code integration order

1. Generate and build the minimal CubeIDE project.
2. Confirm the actual clock tree and download / debug with ST-Link.
3. Add the four static FreeRTOS tasks and heartbeat counters.
4. Add the static SP command queue and connect the portable communication service.
5. Add USART2 DMA + IDLE, TIM3 t3.5, and RS485 DE / DMA / TC driver.
6. Connect the frame receiver to Task_Comm and the SP queue to Task_Control.
7. Capture TX / RX / DE waveforms and run Modbus Poll / QModMaster tests.

Do not mark W1 complete until the CubeIDE build, ST-Link download and real
TX/RX/DE waveform evidence are recorded.
