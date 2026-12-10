# W1 CubeIDE generation and build checks

2026-12-10 · Development environment observation, pending local confirmation.
No target board or instrument was used.

- Baseline `6816d59` imported with diagnostics for ADC1 DMA binding, SYS.Debug
  and USART2 word length, stop bits, parity and direction. A virtual RIF pin
  was also reported, although it was absent from the input file. Check the
  import log again using the revised project.
- Code generation did not finish. The generator requested authentication to
  download the firmware package. The revision has only been checked against
  local MCU and peripheral definitions. A repeat import was stopped by the
  environment's review of an auxiliary network request.
- The bundled ARM GCC failed to start in the review environment with a Windows
  system DLL relocation error. This does not establish a compiler failure on
  the developer's desktop.

## Checks still required

1. With STM32Cube FW_F4 V1.28.3 installed, open the revised IOC in CubeIDE
   1.19.0. Check ADC1/DMA, USART2 LL, SWD and TIM3 OPM as described in the
   [configuration worksheet](../w1_cubeide_configuration.md).
2. Inspect the generated sources and project diff. Confirm FreeRTOS settings,
   application include paths and retained linker section. Check the actual
   ARM GCC version, then build and preserve the Console output.
3. Keep board download, timing captures and fault injection results separate
   from these host observations.
