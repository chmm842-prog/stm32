# STM32CubeIDE firmware project

Target: 嘉立创·天空星 STM32F407VET6 青春版核心板, PCB V1.0.

## Project files

- `firmware.ioc`: STM32CubeMX 6.15.0 configuration for STM32F407VETx / LQFP100.
- `.project` / `.cproject`: STM32CubeIDE managed GNU Make project metadata.
- `STM32F407VETX_FLASH.ld`: 512KB Flash / 128KB SRAM / 64KB CCM linker layout, including the retained `.noinit_ccm` black-box section.
- `app/` and `protocol/`: portable W1 application and Modbus modules already tracked in this repository.

## First local generation in STM32CubeIDE 1.19.0

1. Open `firmware.ioc` from this folder in STM32CubeIDE.
2. Confirm Project Manager > Toolchain / IDE is `STM32CubeIDE` and the firmware package is `STM32Cube FW_F4 V1.28.3` (install that package if the local package manager reports it missing).
3. Generate code. CubeMX should populate `Core/`, `Drivers/` and `Middlewares/` with the STM32 HAL, CMSIS and FreeRTOS sources required by the selected configuration.
4. Review the complete generated diff. In particular, verify the HSE / PLL clock tree, PC0 / ADC1_IN10, ADC1 DMA2 Stream0, TIM2 TRGO, USART2 DMA1 Stream5/6, TIM3 t3.5, TIM7 HAL timebase and FreeRTOS CMSIS_V2 settings.
5. Confirm the generated `FreeRTOSConfig.h` has static allocation enabled, `configCHECK_FOR_STACK_OVERFLOW == 2`, `configUSE_MALLOC_FAILED_HOOK == 1`, and `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY == 5`.
6. Build with Project > Build Project. Record the actual GNU Make / ARM GCC commands from the Console before adding a firmware-build CI job.

## Current limitation / status

The repository now contains the CubeMX configuration, CubeIDE project shell, USART2 / DMA / TIM3 RS485 LL driver source, Task_Comm TX adapter and deterministic host mocks. The remote authoring environment does not have STM32CubeIDE, STM32CubeMX or `arm-none-eabi-gcc`; therefore the CubeMX code-generation step and the target firmware build have **not** been executed here. The portable driver core and STM32 register adapter have only been host-checked (the target adapter against API-shape stubs); do not treat the project as build-verified until the local CubeIDE generation and real target build succeed.

The generated CubeMX default task is a temporary static placeholder. Use `app_rs485_modbus_init(1U, 0U, true)` after `osKernelInitialize()` and after `MX_GPIO_Init()`, `MX_DMA_Init()`, `MX_USART2_UART_Init()` and `MX_TIM3_Init()`, but before `osKernelStart()`. This wrapper binds `rs485_ll_tx_start()` to the existing Task_Comm service and starts RX DMA only after `app_rtos_init()` succeeds. Replace the generated USART2, DMA1 Stream5/6 and TIM3 IRQ bodies with the hooks in `firmware/hal_bsp/rs485/README.md`; keep the Modbus master silent until the scheduler is running. Do not call the placeholder `MX_FREERTOS_Init()` when using the application-owned static task setup.

## Board and analog safety

- PA0 is the onboard user button and is not used for HIL ADC.
- HIL ADC is PC0 / ADC1_IN10 by explicit user approval; verify the analog wire and clamp network before connecting the 4–20mA loop.
- PD7 RS485_DE is initialized low in the IOC. Verify the actual SP3485 DE and /RE polarity before connecting the module.
- Do not connect the 24V motor supply during initial MCU / RS485 bring-up. Never hot-plug the motor.

## RS485 LL driver

The W1 branch now contains:

- `hal_bsp/rs485/rs485_ll.c/.h`: portable receive timing / TX direction state machine.
- `hal_bsp/rs485/rs485_ll_stm32_port.c/.h`: STM32F4 LL + DMA register adapter for USART2, DMA1 Stream5/6, TIM3 and PD7.
- `app/app_rs485_modbus.c/.h`: startup wrapper connecting the LL TX adapter to Task_Comm.
- `tests/test_rs485_ll.c`: deterministic DMA / TIM / USART mocks covering t1.5, t3.5, recovery, TX ownership and USART TC direction release.

See [RS485 integration and bring-up guide](hal_bsp/rs485/README.md) for IRQ hooks and startup order. The 15 host mock cases are included in the successful branch CI (CTest 12/12); they do not replace CubeIDE target compilation or logic-analyzer evidence.
