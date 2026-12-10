# W1 STM32CubeIDE configuration worksheet

Status: **CubeIDE project metadata and firmware.ioc configuration are now prepared; CubeMX-generated Core / Drivers / Middlewares source and a real target build remain pending.**
The user approved PC0 / ADC1_IN10 for HIL ADC. Physical crystal marking, expansion-header soldering and continuity still require board-side checks.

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
| USART2 | LL driver; **115200 bit/s, 8N1 frozen W1 compatibility profile**; PA2 TX, PA3 RX (alternate USART2 mapping; board docs list PD5/PD6 as the default board UART2 route) | Pending header continuity check |
| USART2 RX DMA | DMA1 Stream 5, Channel 4, circular mode, NDTR=2; HT/TC alternate once per byte, priority 6 | Pending CubeIDE generation |
| USART2 TX DMA | DMA1 Stream 6, Channel 4, normal mode | Pending CubeIDE generation |
| RS485 direction | PD7 GPIO output for DE/RE | Pending module polarity / board check |
| RTU gap timer | TIM3 one-pulse; 1MHz counter, single 1875µs timeout (ARR=1874); DMA ISR reads through the 1750µs t3.5 edge and subtracts 87µs character time | Requires confirmed APB1 timer clock and measured DMA ISR latency |
| USART2 / DMA1 Stream5 / Stream6 / TIM3 IRQ | Priority 6 | Must be FreeRTOS syscall-safe; Stream5 receives one interrupt per byte |
| FreeRTOS | CMSIS_V2 interface | Pending CubeIDE middleware generation |
| HIL ADC | PC0 / ADC1_IN10; ADC1, TIM2_TRGO 1kHz rising edge, DMA2 Stream0 circular; PA0 reserved for board key | User-approved; included in firmware.ioc; physical signal continuity pending |


## 3.1 Frozen Modbus bench profile

- Serial format: **115200 bit/s, 8 data bits, no parity, 1 stop bit (8N1)**; slave address 1. This is an intentional compatibility profile. Do not describe it as strict no-parity 11-bit Modbus framing; 8N2 is the no-parity 11-bit alternative and 8E1 is the even-parity alternative.
- Modbus Poll / QModMaster initial settings: 115200 8N1, slave ID 1, response timeout **200ms**, and at least **2ms** silent interval between requests.
- W1 timing: fixed t1.5 = 750µs and t3.5 = 1750µs. DMA1 Stream5 uses a two-byte circular buffer; HT/TC alternate once per byte. The priority-6 DMA ISR timestamps byte completion with TIM3 at 1MHz and subtracts 87µs (10 bits at 115200 8N1) to estimate inter-character silence. TIM3 runs one continuous one-shot interval of 1875µs (ARR=1874): the DMA ISR can distinguish 1749µs from 1750µs while the counter is still running; if no new byte arrives, TIM3 publishes the candidate at t3.5 + 125µs. The 125µs is a boundary guard, not a changed t3.5 threshold. ISR latency jitter and CPU load require target measurement.
- Slave response rules: no response for CRC errors, other slave addresses or broadcasts; send exception responses for valid addressed requests with invalid function / address / value; send one response for each valid unicast request.
- A TX start refusal may be retried at most three times, one FreeRTOS tick apart, within three ticks. Once the adapter accepts and copies a response, do not retry it. DMA transfer-complete must be followed by USART TC before PD7 is driven low.
- If a master read times out, retry once. If an SP write times out, read SP back with FC03 before deciding whether to resend. The 200ms timeout is an initial bench setting and must be reviewed against captured response latency.

## 4. Board-specific pin reservations

- PA0 is connected to the onboard user button and is reserved as `BOARD_KEY`; HIL ADC must not be assigned to PA0.
- PC0 / ADC1_IN10 is the user-approved HIL ADC input. The `.ioc` assigns ADC1 channel 10, TIM2 TRGO rising-edge trigger at 1kHz, and DMA2 Stream0 circular mode. ADC sampling time is set to 84 ADC cycles; the firmware will own the 10-sample DMA buffer.
- PD7 is `RS485_DE` and is initialized low; verify the actual SP3485 DE and /RE polarity before connecting the module.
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

The W1 branch now contains `firmware/app/rtos_app.c/.h` and the RS485 LL integration:
- Four CMSIS_V2 tasks with static TCBs and stacks.
- A static SP message queue (initial depth 4; pending review).
- Task_Comm owns the Modbus service and publishes accepted SP updates to Task_Control.
- `firmware/hal_bsp/rs485/rs485_ll.c/.h` implements the portable RX timing / TX direction state machine; `rs485_ll_stm32_port.c/.h` binds USART2, DMA1 Stream5/6, TIM3 and PD7 through STM32F4 LL / registers.
- `firmware/app/app_rs485_modbus.c/.h` binds `rs485_ll_tx_start()` to the existing Task_Comm service and starts RX only after `app_rtos_init()` succeeds.
- RX DMA HT/TC events deliver one byte at a time; TIM3 and the RTU receiver implement t1.5 discard, t3.5 completion and recovery. Only a candidate completed at t3.5 notifies Task_Comm.
- Task_Comm wraps the bounded frame copy/slot-release operation in a short `taskENTER_CRITICAL()` section so priority-6 producer ISRs cannot interleave with SPSC queue metadata updates; protocol parsing and TX startup remain outside the critical section.
- Task heartbeats are present; watchdog supervision is not implemented in W1.
- Initial stack allocations: Control 512, Comm 512, Storage 384, Monitor 256 StackType_t words. These are provisional until target high-water marks are measured.
- Host CI runs the Task_Comm frame-processing step using deterministic CMSIS mocks. It does not verify target scheduling, interrupt masking, or the CubeIDE/CMSIS/FreeRTOS ABI.

### RX timing contract and pending LL integration

For the W1 115200 bit/s profile, use t1.5 = 750 µs and t3.5 = 1750 µs
([Modbus serial-line guide, §2.5.1.1](https://www.modbus.org/file/secure/modbusoverseriallegacy.pdf#page=13)).
USART2 RX DMA uses a two-byte circular buffer (NDTR=2): half-transfer and
transfer-complete flags alternate once per byte. The priority-6 DMA ISR
copies each byte into the RTU collector and reads the 1 MHz TIM3 counter.
Subtract the rounded 87 µs 8N1 character time from the interval between
successive DMA service events to estimate inter-character silence. A gap
>750 µs and <1750 µs invalidates the whole candidate until t3.5; at >=1750 µs
finish the preceding candidate before appending the new byte. If both DMA
flags are pending together, byte timing is lost: discard the candidate and
restart the receiver DMA. TIM3 runs a single 1875 µs one-shot interval (PSC=83, ARR=1874). Its
counter remains running across the 1750 µs t3.5 threshold, allowing the DMA ISR
to classify a byte completion at 1749 µs versus 1750 µs even if the TIM3 update
IRQ has not run yet. If no byte arrives, the TIM3 update at 1875 µs publishes
the candidate. The extra 125 µs is a boundary guard, not a change to t3.5.
ISR-entry latency affects the measured gap, so record worst-case latency and
CPU load on the target board. All RX producer calls are serialized
by the NVIC priority-6 ISR ordering; no FreeRTOS API is called from DMA RX
or TIM3 before the t3.5 callback notifies Task_Comm.

Host tests now exercise the decision boundaries, overrun / UART-error recovery, TX busy refusal, stable response ownership and DE release only after USART TC. The target register adapter has only been syntax-checked against API-shape stubs; CubeMX generation, ARM target compilation and real TIM3/DMA/USART ordering remain unverified. Capture continuous RX, gaps at 750/751µs and 1749/1750µs, a valid following frame, and worst-case DMA ISR latency with the stepper interrupt active.

### TX adapter contract and pending board checks

Task_Comm processes each queued request once. An adapter returning true must
already own a stable copy of the response. False guarantees that nothing was
queued or sent. Only in that case can the same bytes be retried. The adapter
must check for an occupied bus or active reception before asserting DE, even
when the receive ISR has not yet observed the incoming bytes.

The provisional limit is three start attempts in total, one kernel tick apart.
Cancel on a failed delay, new RX data observed after dequeue, or elapsed time
of three ticks or more before a retry. These are kernel ticks, independent of
the TIM3 frame timer. Validate the budget against measured bus timing and
master timeout. Count each refused start in `g_app_tx_start_rejections` and
each abandoned response in `g_app_tx_dropped_responses`. A successful handoff
does not prove physical transmission. A lost acknowledgement does not undo
an accepted SP. Read SP with FC03 after a timeout before issuing another write.

These are bring-up defaults, not accepted operating limits: SP queue depth 4,
at most 3 attempts, 1 tick between retries, and no retry at an elapsed 3 ticks
or more. Record the real FreeRTOS tick frequency and the master's response
timeout. With TX/RX/DE captures, measure request-end to first response byte,
response completion, and DE release after USART TC. Include short and long
responses, back-to-back requests, forced TX busy and SP queue saturation.
Record retries, abandoned responses and SP readback before tuning values.
Neither the retry cutoff nor host mocks establish an end-to-end response deadline.

## 7. CubeIDE project generation and integration order

1. Open `firmware/firmware.ioc` in STM32CubeIDE 1.19.0 (CubeMX 6.15.0) and generate code with Toolchain / IDE = STM32CubeIDE and STM32Cube FW_F4 V1.28.3.
2. Inspect the generated diff. Confirm ADC1 channel 10 is bound to PC0 and DMA2 Stream0 Channel 0, TIM3 uses one-pulse mode, and USART2 uses LL with 8N1. Verify SWD still uses PA13/PA14. Confirm HSE 8MHz, SYSCLK 168MHz, APB1 42MHz, APB2 84MHz, TIM7 HAL timebase, PC0 / ADC1_IN10, ADC1 DMA2 Stream0, TIM2 TRGO 1kHz, USART2 PA2/PA3 + DMA1 Stream5/6, TIM3 prescaler 83 / period 1874, and PD7 reset-low.
3. Confirm `FreeRTOSConfig.h` has static allocation enabled, stack overflow checking level 2, malloc-failure hook, and `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5`.
4. Build the generated CubeIDE project and record the actual GNU Make / ARM GCC command from the Console. CubeMX generation and target build have not been executed in the remote authoring environment.
5. Download / debug with ST-Link; read DEV_ID 0x413, verify the actual clock and BOR Level 3.
6. The RS485 LL driver source is now present under `firmware/hal_bsp/rs485/`; after generation, compile it against the real STM32CubeF4 headers and inspect all DMA / USART / TIM3 register settings.
7. Replace the CubeMX placeholder task with the application-owned static task startup. After `MX_GPIO_Init()`, `MX_DMA_Init()`, `MX_USART2_UART_Init()`, `MX_TIM3_Init()` and `osKernelInitialize()`, call `app_rs485_modbus_init(1U, 0U, true)` before `osKernelStart()`. It binds the driver TX adapter, calls `app_rtos_init()` and starts RX DMA. If it returns false, call `Error_Handler()` and do not start the scheduler. A resource creation failure during RTOS initialization is fail-stop and requires reset. Keep the Modbus master silent until the scheduler is running.
8. In the generated `stm32f4xx_it.c`, route DMA1 Stream5/6, USART2 and TIM3 vector bodies to the hooks in `firmware/hal_bsp/rs485/README.md`; do not define duplicate IRQ vectors. Capture TX / RX / DE waveforms and run Modbus Poll / QModMaster tests.

Do not mark W1 complete until the CubeIDE build, ST-Link download and real
TX/RX/DE waveform evidence are recorded.
