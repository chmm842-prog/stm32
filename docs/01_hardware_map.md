# Hardware map and board bring-up record

Status: **board model, PCB revision and HIL ADC pin decision confirmed by the user; official board resources cross-checked; physical continuity and bring-up evidence remain pending.**

This file separates (1) user-confirmed board identity, (2) official board documentation,
(3) project signal allocation, and (4) measurements that still require the actual board.
A design pin assignment is not proof of continuity until checked on the assembled board.

## 1. Board identity

| Item | Current value | Evidence / status |
|---|---|---|
| Board | 嘉立创·天空星 STM32F407VET6 青春版核心板 | User-confirmed |
| PCB revision | V1.0 | User-confirmed |
| MCU | STM32F407VET6, LQFP100 | User-provided chip marking; verify with ST-Link DEV_ID |
| Core clock target | 168MHz | Board / MCU target |
| Internal Flash / SRAM | 512KB / 192KB | STM32F407VET6 |
| HSE | 8MHz crystal | User-confirmed specification and LCKFB official board docs; physical marking still to inspect |
| LSE | Not populated on Youth Edition | LCKFB official board docs |
| USB | Type-C, USB device on PA11/PA12; board power input | LCKFB official board docs |
| Debug | SWD PA13/PA14; SWO PB3; UART1 PA9/PA10 on 2×5 debug header | LCKFB official board docs; header is documented as unpopulated |
| Expansion headers | Two 40-pin headers expose GPIO | LCKFB official board docs; headers are documented as unpopulated; actual soldering state unknown |
| TF card | Socket fitted; SDIO 4-bit; card detect PD3, active low | LCKFB official board docs |
| Onboard SPI Flash | Reserved footprint, not populated on Youth Edition | User-confirmed and LCKFB official board docs |
| Ethernet PHY | Not populated on this core board | User-confirmed |
| Onboard LED | PB2, active high | LCKFB board resource documentation |
| User button | PA0 | LCKFB board resource documentation |
| ST-Link / DEV_ID | Not yet tested | Read actual DEV_ID; expected STM32F407 family ID 0x413 |
| BOR | Target Level 3 | Must be configured and captured on actual board |

Official references:
- https://wiki.lckfb.com/zh-hans/fdb/skystar.html
- https://wiki.lckfb.com/zh-hans/fdb/micropython/introduction.html
- https://wiki.lckfb.com/zh-hans/tkx/hardware/schematic.html

## 2. Board-level resources and known pin reservations

| MCU pin / group | Board function | Project impact |
|---|---|---|
| PA0 | Onboard user button | Reserved for the board button input; no longer used by HIL ADC. |
| PB2 | Onboard LED, active high | Available for board bring-up/status indication; actual LED polarity should be checked during bring-up. |
| PC0 | HIL current-loop ADC input, ADC1_IN10 | **User-approved allocation:** use PC0 for ADC1; verify external analog wiring and expansion-header continuity on the actual board. |
| PD3 | TF-card detect, active low | Do not allocate to HOME switch; current HOME allocation PE3 is separate. |
| PC8–PC12, PD2 | TF-card SDIO 4-bit signals | Avoid if the TF card interface is to remain available. |
| PA11 / PA12 | USB D− / D+ | Reserved while using the Type-C USB device interface. |
| PA13 / PA14 | SWDIO / SWCLK | Keep reserved for ST-Link debugging. |
| PB3 | SWO | Keep reserved if SWO trace is used. |
| PH0 / PH1 | HSE 8MHz oscillator pins | Reserved. |
| PC14 / PC15 | LSE oscillator footprint / pins | LSE is not populated on the Youth Edition; do not enable LSE in CubeMX. |
| PA9 / PA10 | USART1 TX/RX exposed on debug connector | Current VOFA+ USART1 allocation is compatible in principle; verify the 2×5 header is soldered and avoid a second driver on these lines. |
| PA2 / PA3 | USART2 alternate TX/RX mapping used by this project | Not listed as a core-board onboard peripheral in the official core-board resource list; the documented default board UART2 mapping is PD5/PD6. PA2/PA3 are retained as the project's alternate USART2 mapping, pending header continuity check. |
| PB13 / PB14 / PB15 | Project's SPI2 alternate SCK/MISO/MOSI mapping for external W25Q64 | Youth Edition onboard SPI Flash is not populated; still inspect the reserved footprint routing and verify expansion-header access before wiring. |

The core board is distinct from the SkyStar foundation/learning baseboard. Do not
apply the learning-baseboard LAN8720, isolated RS485, CAN, display, or TMC2209
pin assignments to this standalone core board.

## 3. W1 project signal allocation

The following is the current system-design allocation, pending physical continuity checks.

| Function | Peripheral / resource | MCU pin / DMA | Verification |
|---|---|---|---|
| RS485 TX | USART2 | PA2 | Alternate USART2 pin mapping; pending continuity check |
| RS485 RX | USART2 | PA3 | Alternate USART2 pin mapping; pending continuity check |
| RS485 DE/RE | GPIO output | PD7 | Pending module polarity and continuity check |
| USART2 RX | DMA1 Stream 5, Channel 4 | Two-byte circular buffer in main SRAM; HT/TC alternate per byte, IRQ priority 6 | Pending CubeIDE generation and runtime timing check |
| USART2 TX | DMA1 Stream 6, Channel 4 | Main SRAM buffer only | Pending CubeIDE generation and runtime check |
| RTU t1.5 / t3.5 | TIM3 one-pulse | APB1 timer clock; 1MHz tick, single 1875µs timeout (ARR=1874); DMA ISR distinguishes 750µs / 1750µs thresholds by subtracting 87µs character time | Pending clock-tree, ISR-latency and timer measurement |
| USART2 / DMA1 Stream5 / Stream6 / TIM3 IRQ | NVIC | Priority 6 | Must remain FreeRTOS syscall-safe (numerically 5 or greater); RX DMA IRQ occurs once per byte |
| SWDIO / SWCLK | Serial Wire | PA13 / PA14 | Board-documented; ST-Link connection not yet tested |
| CAN RX/TX | CAN1 | PD0 / PD1 | External transceiver required; pending continuity and module check |
| Stepper STEP | TIM4_CH1 | PD12 | External driver; pending continuity check |
| Stepper DIR | GPIO | PD13 | External driver; pending continuity check |
| TMC2209 UART | USART6 | PC6 / PC7 | External driver; pending module and continuity check |
| Encoder SPI1 | SPI1 | PA5 / PA6 / PA7; software CS PC4 | External encoder; pending continuity check |
| HOME switch | EXTI3 | PE3 | External sensor; separate from onboard TF detect PD3 |
| Emergency-stop control / feedback | GPIO | PD14 / PD15 | Safety circuit pending physical verification |
| HIL DAC output | DAC1_CH1 | PA4 | External V/I loop; pending analog-front-end check |
| HIL ADC readback | ADC1_IN10 | PC0 | **Approved by user; external signal wiring and physical continuity pending** |
| External W25Q64 | SPI2 alternate pins | PB13 / PB14 / PB15; CS PB12 | External device required; board's onboard SPI Flash is not populated |
| VOFA+ | USART1 | PA9 / PA10 | External USB-TTL; shares the board's debug-header UART1 routing |

## 4. Clock target

The SkyStar STM32F407VET6 Youth Edition uses a nominal 8MHz HSE crystal.
The project clock target is:

- HSE = 8MHz, crystal/ceramic resonator mode (not external bypass mode).
- PLLM = 8, PLLN = 336, PLLP = 2, PLLQ = 7.
- SYSCLK / HCLK = 168MHz.
- APB1 = 42MHz (APB1 timer clock = 84MHz).
- APB2 = 84MHz (APB2 timer clock = 168MHz).
- PLLQ output = 48MHz for USB FS.

This is the CubeMX configuration target based on the supplied board model and
official documentation. Inspect the actual crystal marking before the first
firmware download; if it differs from 8MHz or the board oscillator circuit is
not a crystal, stop and recalculate the clock tree.

LSE is not populated on the Youth Edition. Do not configure LSE as the RTC clock
source; if RTC is later enabled, choose and validate an available source such as LSI.

## 5. ADC pin allocation decision (approved)

The original HIL ADC allocation PA0 / ADC1_IN0 conflicted with the SkyStar
Youth Edition onboard user button. The user explicitly approved option A on
2026-12-10: **use PC0 / ADC1_IN10 for the HIL current-loop ADC input**.

The analog front end is unchanged: 150Ω 0.1% shunt, 1kΩ series resistor,
Schottky clamps to 3.3V/GND and the pin-side capacitor remain as specified in
`docs/00_system_design_spec.md`. PA0 is reserved for the onboard user button.

The design baseline and CubeMX configuration are updated accordingly. The
remaining physical checks are the actual external signal wire to PC0, expansion
header soldering / continuity, and safe ADC readings before connecting the
current loop. Do not connect the 4–20mA loop until the front-end voltage range
and clamp behavior have been checked.

## 6. User / physical evidence still required

- [x] Board product name and PCB revision supplied by user.
- [x] MCU marking, package, nominal HSE, LSE fitment and board resources supplied by user / cross-checked against official docs.
- [ ] Clear front/back photos; verify actual crystal marking, header soldering and component population.
- [ ] Confirm expansion 2×40P and debug 2×5P headers are soldered or install the required headers.
- [ ] Read actual MCU DEV_ID 0x413 using ST-Link.
- [ ] Configure BOR Level 3 and save the actual option-byte screenshot.
- [ ] Verify 3.3V and 5V rails with a multimeter.
- [ ] Verify USART2 PA2 / PA3, PD7 and external-module pins with power removed.
- [x] HIL ADC pin decision: PC0 / ADC1_IN10 approved by user; [ ] verify the external signal is physically wired to PC0.
- [ ] Confirm SP3485 module model and whether DE and /RE are separate or tied.
- [ ] Confirm emergency-stop feedback wiring option before W2.

## 7. Bring-up evidence checklist

- [ ] Confirm no short between 3.3V / 5V and GND before powering.
- [ ] Connect ST-Link using SWD; read DEV_ID 0x413.
- [ ] Configure BOR Level 3 and save the actual option-byte screenshot.
- [ ] Confirm 3.3V and 5V rails with a multimeter.
- [ ] Verify HSE frequency against crystal marking.
- [ ] Verify USART2 PA2 / PA3 and PD7 continuity with power removed.
- [ ] Verify the 4–20mA analog input reaches PC0 and is not shorted / loaded by another board function.
- [ ] Verify DMA and TIM3 configuration after CubeIDE generation.
- [ ] Capture TX, RX and DE with the logic analyzer; confirm DE falls only after USART TC.
- [ ] Record all measured values, screenshots and test conditions under docs/debug_logs.

**Safety:** Do not connect the 24V motor supply during initial MCU / RS485 bring-up.
Never hot-plug the motor. Before the first 24V connection, check wiring and polarity.
