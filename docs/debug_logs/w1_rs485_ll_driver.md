# W1 RS485 LL driver implementation record

Date: 2026-12-10

## Implemented source

- Added firmware/hal_bsp/rs485/rs485_ll.c and rs485_ll.h: portable RX timing / TX state machine.
- Added rs485_ll_stm32_port.c and rs485_ll_stm32_port.h: STM32F4 USART2, DMA1 Stream5/6, TIM3 and PD7 adapter.
- Added firmware/app/app_rs485_modbus.c and app_rs485_modbus.h: binds the TX callback to the existing Task_Comm service.
- Added tests/test_rs485_ll.c: deterministic hardware-port mocks.
- Updated CubeIDE metadata so hal_bsp/ is compiled and hal_bsp/rs485 is an include directory.
- Enabled DMA1 Stream5 IRQ at priority 6 in firmware.ioc.

## RX timing implementation

The frozen profile remains 115200 bit/s, 8N1, slave address 1.

RX uses a two-byte circular DMA buffer (NDTR=2). DMA HT and TC alternate after each received byte. The driver measures the interval between successive DMA ISR service events with TIM3 at 1 MHz and subtracts the rounded 87 us character duration (10 bits / 115200 bit/s) to estimate the silence from the prior character end to the next character start.

- Exactly 750 us is accepted; a measured gap above 750 us and below 1750 us invalidates the candidate.
- At or above 1750 us, the previous candidate is completed before the new byte is appended.
- TIM3 runs one 1875 us one-shot interval (PSC=83, ARR=1874). The DMA ISR can read the still-running counter across the 1750 us t3.5 edge and distinguish 1749 us from 1750 us; if no byte arrives, TIM3 publishes the candidate at 1875 us. The extra 125 us is a boundary guard, not a changed t3.5 threshold.
- If HT and TC flags are both pending together, byte timing is no longer reconstructable; the driver discards the candidate and restarts RX DMA.

The single-shot interval avoids losing the t3.5 boundary when the DMA and TIM3 IRQs are pending together. The DMA ISR service timestamp still includes interrupt-entry latency. The 87 us correction and 1 MHz timer resolution are not proof of target timing accuracy. Measure worst-case ISR latency and CPU load with the stepper interrupt active.

## TX state machine

- Refuse TX while the RX candidate is active, the RX line is low, an RX DMA event is pending, or another TX is active.
- Copy the response into driver-owned SRAM before returning true to Task_Comm.
- Assert PD7, disable RX, and start DMA1 Stream6.
- DMA TC only means the last byte reached USART DR. Enable USART TC interrupt and keep PD7 high.
- Only USART TC (last stop bit complete) releases PD7 and re-enables RX.
- A false TX-start result guarantees no bytes started; a true result must not be retried by Task_Comm.

## Software verification performed

- Strict GCC C99 build of the portable driver core: passed.
- GCC -fanalyzer: passed with no diagnostics.
- AddressSanitizer + UndefinedBehaviorSanitizer: 15 RS485 mock cases passed.
- Local CMake / CTest for the isolated RS485 mock target: 1/1 CTest passed.
- STM32 register adapter syntax check against API-shape mocks: passed. This is not a compile against the actual STM32CubeF4 headers.
- GitHub Actions run 48576186972 for latest branch head 802f173: passed; CTest 12/12. RS485 / CubeMX config code head b8c815c also passed run 48576126014.

## Not yet verified

- CubeMX generation from firmware.ioc.
- Real STM32CubeIDE 1.19.0 / ARM GCC target compile and link.
- ST-Link download and on-board run.
- Actual PA2 / PA3 / PD7 continuity and SP3485 DE / /RE wiring.
- Logic-analyzer capture proving DE falls after USART TC.
- Actual DMA ISR worst-case latency / CPU load, including while the stepper interrupt is active.
- Modbus Poll / QModMaster communication against the real board.

No physical measurements, waveform results, or target-build success are claimed in this record.
