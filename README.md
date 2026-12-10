# STM32 Valve HIL Controller

STM32F407VET6 + FreeRTOS valve / flow closed-loop control prototype.

## Project status

- Design baseline: `docs/00_system_design_spec.md` v1.0.3 (SkyStar Youth Edition board and PC0 / ADC1_IN10 HIL ADC pin confirmed).
- Main branch: Modbus RTU parser, response builder and RAM register access merged.
- W1 development branch: portable RTU frame queue, Task_Comm SP publication service and static CMSIS_V2 task scaffold are implemented; the branch CI also compiles the RTOS layer against API-shape mocks.
- STM32CubeIDE project shell is being added under `firmware/` (`firmware.ioc`, `.project`, `.cproject`, linker script). The `.ioc` targets STM32F407VET6 / HSE 8MHz, USART2 DMA, TIM3 t3.5, FreeRTOS CMSIS_V2 and HIL ADC PC0 / ADC1_IN10. CubeMX-generated HAL / CMSIS / FreeRTOS sources and the real CubeIDE build remain pending; mock compilation is not a target build.
- Hardware measurements: pending; no unmeasured values are claimed as test results.

## Host tests

Requirements: GCC, CMake 3.20+, and Git.

Initialize the pinned Unity test-framework submodule:

```bash
git submodule update --init --recursive
cmake -S . -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

The current W1 branch adds RTU receive-queue and communication-service tests to the original Modbus tests, plus a compile-only CMSIS_V2 mock check. Latest branch CI: 60 Unity assertions across five CTest executables; the RTOS mock compile is separate from CTest.

## Firmware

The target firmware project will be generated and built with STM32CubeIDE 1.19.0
(integrated CubeMX, IDE-managed GNU Make). The root CMake project is only for
host-side tests; it is not a replacement firmware build system.

## Evidence policy

Hardware behavior, timing, electrical measurements, and reliability claims must
be supported by captured test evidence. Untested items remain marked pending.
