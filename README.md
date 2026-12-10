# STM32 Valve HIL Controller

STM32F407VET6 + FreeRTOS valve / flow closed-loop control prototype.

## Project status

- Design baseline: `docs/00_system_design_spec.md` v1.0.6 (SkyStar Youth Edition board, PC0 / ADC1_IN10 HIL ADC pin and W1 RS485 single-shot t3.5 boundary timing baseline confirmed).
- Main branch: Modbus RTU parser, response builder and RAM register access merged.
- W1 development branch: portable RTU frame queue, Task_Comm SP publication service, static CMSIS_V2 task scaffold and STM32F4 RS485 LL driver source are implemented. The new driver uses DMA1 Stream5 two-byte circular RX (HT/TC per byte), TIM3 t1.5/t3.5 timing with a 125us boundary guard, DMA1 Stream6 TX, and USART TC before PD7 release. app_rs485_modbus_init() binds the driver to Task_Comm.
- STM32CubeIDE project shell exists under `firmware/` (`firmware.ioc`, `.project`, `.cproject`, linker script). The `.ioc` enables DMA1 Stream5/6, USART2, TIM3 and priority-6 IRQs; the CubeMX-generated HAL / CMSIS / FreeRTOS sources and real ARM target build remain pending. Host mocks and API-shape syntax checks are not a target build.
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

The W1 branch adds RTU receive-queue and communication-service tests, a CMSIS_V2 API-shape compile check, and 15 RS485 driver mock cases covering t1.5 / t3.5 boundaries, error recovery, TX ownership, and USART TC / DE sequencing. GitHub Actions run 48571243057 for head 77030e0 passed with CTest 12/12. The STM32 register adapter is not compiled against real CubeIDE headers in host CI; target build and hardware evidence remain pending.

## Firmware

The target firmware project will be generated and built with STM32CubeIDE 1.19.0
(integrated CubeMX, IDE-managed GNU Make). The root CMake project is only for
host-side tests; it is not a replacement firmware build system.

## Evidence policy

Hardware behavior, timing, electrical measurements, and reliability claims must
be supported by captured test evidence. Untested items remain marked pending.
