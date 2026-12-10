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

The repository now contains the CubeMX configuration and CubeIDE project shell. The remote authoring environment does not have STM32CubeIDE, STM32CubeMX or `arm-none-eabi-gcc`; therefore the CubeMX code-generation step and the target firmware build have **not** been executed here. Do not treat the project as build-verified until the local CubeIDE generation and build succeed.

The generated CubeMX default task is a temporary static placeholder. Before W1 is accepted, integrate `app_rtos_init()` and the four static application tasks in `firmware/app/rtos_app.c`, then remove the placeholder task in a controlled regeneration / user-code-preserving change.

## Board and analog safety

- PA0 is the onboard user button and is not used for HIL ADC.
- HIL ADC is PC0 / ADC1_IN10 by explicit user approval; verify the analog wire and clamp network before connecting the 4–20mA loop.
- PD7 RS485_DE is initialized low in the IOC. Verify the actual SP3485 DE and /RE polarity before connecting the module.
- Do not connect the 24V motor supply during initial MCU / RS485 bring-up. Never hot-plug the motor.
