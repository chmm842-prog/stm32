# STM32 Valve HIL Controller

STM32F407VET6 + FreeRTOS valve / flow closed-loop control prototype.

## Project status

- Design baseline: `docs/00_system_design_spec.md` v1.0.2.
- Main branch: Modbus RTU parser, response builder and RAM register access merged.
- W1 development branch: portable RTU frame queue and Task_Comm SP publication service are under development.
- STM32CubeIDE project and `.ioc`: pending board model, schematic and actual HSE frequency confirmation.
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

The current W1 branch adds RTU receive-queue and communication-service tests to the original Modbus tests. Check GitHub Actions on the branch for the latest result.

## Firmware

The target firmware project will be generated and built with STM32CubeIDE 1.19.0
(integrated CubeMX, IDE-managed GNU Make). The root CMake project is only for
host-side tests; it is not a replacement firmware build system.

## Evidence policy

Hardware behavior, timing, electrical measurements, and reliability claims must
be supported by captured test evidence. Untested items remain marked pending.
