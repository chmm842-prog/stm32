# RS485 LL driver bring-up

## Hardware allocation

- USART2: 115200 bit/s, 8N1, PA2 TX / PA3 RX.
- RX DMA: DMA1 Stream 5, Channel 4, circular mode, two-byte buffer (NDTR=2). Half-transfer and transfer-complete alternate once per received byte.
- TX DMA: DMA1 Stream 6, Channel 4, normal mode.
- Direction: PD7 drives the SP3485 DE/RE control net; reset state is low.
- Gap timer: TIM3, APB1 timer clock 84 MHz, prescaler 83 gives 1 MHz; one-pulse mode.
- USART2, DMA1 Stream5/6 and TIM3 IRQs use NVIC priority 6.

The two-byte circular RX buffer intentionally produces one DMA interrupt per byte
(about 11,520 interrupts/s at 115200 bit/s). If both HT and TC flags are pending
together, the driver cannot reconstruct the byte timing; it discards the current
candidate and recovers after a fresh t3.5 interval.

## Timing model

8N1 carries 10 bits per character at the frozen W1 profile. One character is
86.806 us; the 1 MHz timer calculation rounds this to 87 us. The DMA ISR measures
the interval between successive byte-completion service events and subtracts
87 us to estimate silence from the previous character end to the next character
start.

- t1.5 = 750 us: a measured gap greater than 750 us and less than 1750 us
  invalidates the entire candidate.
- t3.5 = 1750 us: a gap at or above this threshold finishes the preceding
  candidate before the new byte is appended.
- TIM3 runs one 1875 us one-shot interval (PSC=83, ARR=1874). The counter
  remains running across the 1750 us t3.5 threshold, so the DMA ISR can
  distinguish a 1749 us gap from a 1750 us gap even if the TIM3 update IRQ has
  not run yet. If no new byte arrives, TIM3 publishes the candidate at 1875 us.
  The additional 125 us is a boundary guard, not a change to the t3.5 threshold.

The timer starts from the DMA ISR service point, not a hardware-captured DMA
request edge. ISR-entry latency variation therefore contributes timing jitter.
The 1 MHz counter resolution and software tests do not prove the target timing;
measure worst-case latency and CPU load with the actual clock tree and stepper
interrupt active. A failed / delayed DMA ISR that leaves both byte flags pending
causes a safe candidate discard rather than guessed framing.

## Startup integration

After CubeMX generation, include the following startup sequence in main.c.
Do not call the CubeMX placeholder MX_FREERTOS_Init() when using this
application-owned static task setup.

~~~c
MX_GPIO_Init();
MX_DMA_Init();
MX_USART2_UART_Init();
MX_TIM3_Init();

osKernelInitialize();
if (!app_rs485_modbus_init(1U, 0U, true)) {
    Error_Handler();
}
osKernelStart();
~~~

Call app_rs485_modbus_init() only after the peripheral initializers and
osKernelInitialize(), and before osKernelStart(). It binds the STM32 LL port,
creates the static communication / control tasks through app_rtos_init(),
then starts RX DMA. Keep the Modbus master silent until the scheduler is
running. If initialization returns false, keep DE low and do not start the
scheduler. A fail-stop during RTOS object creation requires reset.

## IRQ vector hooks

Keep the CubeMX-generated vector function definitions, but route their bodies
to the driver hooks. Do not add duplicate vector symbols.

~~~c
void DMA1_Stream5_IRQHandler(void)
{
    rs485_ll_dma_rx_irq_handler(&g_rs485_ll);
}

void DMA1_Stream6_IRQHandler(void)
{
    rs485_ll_dma_tx_irq_handler(&g_rs485_ll);
}

void USART2_IRQHandler(void)
{
    rs485_ll_usart2_irq_handler(&g_rs485_ll);
}

void TIM3_IRQHandler(void)
{
    rs485_ll_tim3_irq_handler(&g_rs485_ll);
}
~~~

The .ioc must enable DMA1_Stream5_IRQn as well as Stream6, USART2 and TIM3,
all at priority 6. The generated USART2 setup must remain LL and 115200 8N1.
USART IDLE is not used as the byte timestamp or frame boundary.

## TX and DE contract

rs485_ll_tx_start() is the app_rtos_init() TX adapter. It refuses a busy bus,
active RX candidate, pending RX DMA event, or non-idle RX line. On acceptance it
copies the response into driver-owned SRAM, disables RX, asserts PD7 and starts
DMA1 Stream6. A false return guarantees no bytes were started; a true return
means the adapter owns the response and Task_Comm must not retry it.

DMA transfer-complete only means the final byte reached USART DR. The driver
then enables USART TC interrupt. Only the USART TC handler (last stop bit sent)
deasserts PD7 and re-enables RX. A DMA error after at least one byte entered USART DR still waits for USART TC
before releasing the bus. If DMA fails before writing any byte, the driver can
release DE immediately because no stop bit is still on the wire.

## Hardware checks still required

- Verify PA2 / PA3 continuity and PD7 polarity with power removed.
- Confirm the SP3485 module ties DE and /RE as expected by the single PD7 net.
- Verify USART2 8N1 / 115200 and the 1 MHz TIM3 clock after CubeMX generation.
- Capture TX, RX and DE with a logic analyzer; confirm DE falls only after USART TC.
- Measure RX DMA ISR latency / CPU load while the stepper interrupt is active.
- Test normal requests, 750 us and 751 us gaps, 1749 us and 1750 us gaps,
  overrun recovery, TX busy refusal, and short / long responses.

No CubeMX generation, ARM target build, download, or physical waveform test has
been performed in the remote authoring environment.
