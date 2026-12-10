# Hardware map and board bring-up record

Status: **incomplete; physical board identity and wiring have not yet been verified.**

This file is the hardware evidence record referenced by AGENTS.md. Do not treat
the design allocation below as proof that the actual development board exposes
these pins or has no onboard conflicts.

## 1. Board identity

| Item | Current value | Evidence / status |
|---|---|---|
| MCU design target | STM32F407VET6, LQFP100 | System design baseline; top marking and DEV_ID still to verify |
| Development board vendor / model | TBD | User confirmation required |
| PCB revision | TBD | User confirmation required |
| Schematic / pinout | TBD | Not yet supplied |
| HSE crystal frequency | TBD | 8MHz is only the candidate in docs/00; must read the board marking or schematic |
| ST-Link connection | TBD | Not yet tested |
| MCU DEV_ID | Expected 0x413 for STM32F407 family | Must be read from the actual MCU |
| BOR level | Target Level 3 | Must be configured and captured on the actual board |

## 2. W1 signal allocation from the design baseline

The following is a **design allocation**, not a verified board-level wiring map.

| Function | Peripheral / resource | MCU pin / DMA | Verification |
|---|---|---|---|
| RS485 TX | USART2 | PA2 | Pending schematic and continuity check |
| RS485 RX | USART2 | PA3 | Pending schematic and continuity check |
| RS485 DE/RE | GPIO output | PD7 | Pending module and board check |
| USART2 RX | DMA1 Stream 5, Channel 4 | Main SRAM buffer only | Pending CubeMX generation and runtime check |
| USART2 TX | DMA1 Stream 6, Channel 4 | Main SRAM buffer only | Pending CubeMX generation and runtime check |
| RTU t3.5 | TIM3 one-pulse | APB1 timer clock; design target 1MHz tick, 1750 counts at 115200 bit/s | Pending clock-tree and timer measurement |
| USART2 / DMA / TIM3 IRQ | NVIC | Priority 6 | Must remain at or below the FreeRTOS syscall-safe urgency threshold (numerically 5 or greater) |
| SWDIO / SWCLK | Serial Wire | PA13 / PA14 | Pending ST-Link connection |

## 3. Clock target (conditional)

The system design target is SYSCLK 168MHz, APB1 42MHz, APB2 84MHz.
The current candidate is HSE 8MHz with PLL M=8, N=336, P=2, Q=7.
**Do not generate or accept the final .ioc clock tree until the actual board HSE
frequency and oscillator mode are confirmed.** If the board uses a different
crystal or bypass clock, recalculate and review the clock tree first.

## 4. Board conflicts to inspect

| Pin / group | Known possible onboard use | Required action |
|---|---|---|
| PA0 | Wake-up key on some F407 boards | Check pull-down / key circuit before using ADC in later W3 |
| PA1 | STEP output; may be shared with onboard Ethernet PHY | Confirm Ethernet PHY is absent or not using the pin |
| PA2 / PA3 | USART2; may be connected to onboard peripherals | Confirm no onboard USB-UART or other circuit drives these pins |
| PA6 / PA7 | SPI1; may be shared with LEDs | Inspect LEDs and resistor links |
| PD7 | RS485 DE/RE; may be routed to LCD header | Confirm no onboard load |
| PD13–PD15 | DIR / E-stop signals; may be routed to LCD header | Confirm no onboard load |
| PE3 | HOME switch; may be connected to a key on some boards | Confirm no onboard pull or switch conflict |
| PB11–PB13 / PA1 / PA2 / PA7 / PC1 / PC4 / PC5 | Possible LAN8720 Ethernet PHY group | If populated, stop and review the complete pin plan |

## 5. User-provided evidence required

- [ ] Exact development-board product name / model and PCB revision.
- [ ] Clear front and back photos of the board, with silkscreen and crystal marking readable.
- [ ] Schematic or official pinout PDF / link, if available.
- [ ] HSE crystal marking and oscillator type (crystal or external clock).
- [ ] Actual MCU top marking and ST-Link DEV_ID readout.
- [ ] SP3485 module model and whether DE and /RE are separate or tied.
- [ ] Confirm which of the two emergency-stop feedback wiring options is present before W2.

## 6. Bring-up evidence checklist

- [ ] Confirm no short between 3.3V / 5V and GND before powering.
- [ ] Connect ST-Link using SWD; read DEV_ID 0x413.
- [ ] Configure BOR Level 3 and save the actual option-byte screenshot.
- [ ] Confirm 3.3V and 5V rails with a multimeter.
- [ ] Verify HSE frequency against schematic / crystal marking.
- [ ] Verify USART2 PA2 / PA3 and PD7 continuity with power removed.
- [ ] Verify DMA and TIM3 configuration after CubeIDE generation.
- [ ] Capture TX, RX and DE with the logic analyzer; confirm DE falls only after USART TC.
- [ ] Record all measured values, screenshots and test conditions under docs/debug_logs.

**Safety:** Do not connect the 24V motor supply during initial MCU / RS485 bring-up.
Never hot-plug the motor. Before the first 24V connection, check wiring and polarity.
