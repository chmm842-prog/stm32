#include "rs485_ll_stm32_port.h"

#include "main.h"
#include "stm32f4xx_ll_bus.h"
#include "stm32f4xx_ll_gpio.h"
#include "stm32f4xx_ll_tim.h"
#include "stm32f4xx_ll_usart.h"

#define RS485_DMA_RX_CLEAR_FLAGS \
    (DMA_HIFCR_CFEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CTEIF5 | \
     DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTCIF5)
#define RS485_DMA_TX_CLEAR_FLAGS \
    (DMA_HIFCR_CFEIF6 | DMA_HIFCR_CDMEIF6 | DMA_HIFCR_CTEIF6 | \
     DMA_HIFCR_CHTIF6 | DMA_HIFCR_CTCIF6)
#define RS485_DMA_RX_ERROR_FLAGS \
    (DMA_HISR_FEIF5 | DMA_HISR_DMEIF5 | DMA_HISR_TEIF5)
#define RS485_DMA_TX_ERROR_FLAGS \
    (DMA_HISR_FEIF6 | DMA_HISR_DMEIF6 | DMA_HISR_TEIF6)
#define RS485_DMA_RX_EVENT_FLAGS (DMA_HISR_HTIF5 | DMA_HISR_TCIF5)
#define RS485_DMA_TX_EVENT_FLAGS DMA_HISR_TCIF6
#define RS485_DMA_CHANNEL_4 (4UL << 25U)
#define RS485_DMA_PRIORITY_HIGH (2UL << 16U)
#define RS485_DMA_RX_CR \
    (RS485_DMA_CHANNEL_4 | RS485_DMA_PRIORITY_HIGH | DMA_SxCR_MINC | \
     DMA_SxCR_CIRC | DMA_SxCR_TCIE | DMA_SxCR_HTIE | DMA_SxCR_TEIE | DMA_SxCR_DMEIE)
#define RS485_DMA_TX_CR \
    (RS485_DMA_CHANNEL_4 | RS485_DMA_PRIORITY_HIGH | DMA_SxCR_DIR_0 | \
     DMA_SxCR_MINC | DMA_SxCR_TCIE | DMA_SxCR_TEIE | DMA_SxCR_DMEIE)

static uint8_t *s_rx_buffer;
static size_t s_tx_length;

static bool rs485_stm32_disable_stream(DMA_Stream_TypeDef *stream)
{
    uint32_t timeout = 100000U;

    stream->CR &= ~DMA_SxCR_EN;
    while (((stream->CR & DMA_SxCR_EN) != 0U) && (timeout > 0U)) {
        --timeout;
    }
    return (stream->CR & DMA_SxCR_EN) == 0U;
}

static bool rs485_stm32_configure(void *context, uint8_t *rx_dma_buffer, size_t rx_dma_length)
{
    (void)context;
    if ((rx_dma_buffer == NULL) || (rx_dma_length != 2U)) return false;

    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);
    if (!rs485_stm32_disable_stream(DMA1_Stream5) ||
        !rs485_stm32_disable_stream(DMA1_Stream6)) {
        return false;
    }

    s_rx_buffer = rx_dma_buffer;
    s_tx_length = 0U;
    DMA1->HIFCR = RS485_DMA_RX_CLEAR_FLAGS | RS485_DMA_TX_CLEAR_FLAGS;

    DMA1_Stream5->PAR = (uint32_t)(uintptr_t)&USART2->DR;
    DMA1_Stream5->M0AR = (uint32_t)(uintptr_t)rx_dma_buffer;
    DMA1_Stream5->NDTR = 2U;
    DMA1_Stream5->FCR = 0U; /* Direct mode; one DMA completion per received byte. */
    DMA1_Stream5->CR = RS485_DMA_RX_CR;

    DMA1_Stream6->PAR = (uint32_t)(uintptr_t)&USART2->DR;
    DMA1_Stream6->FCR = 0U;
    DMA1_Stream6->CR = RS485_DMA_TX_CR;

    LL_USART_DisableDMAReq_RX(USART2);
    LL_USART_DisableDMAReq_TX(USART2);
    USART2->CR1 &= ~USART_CR1_TCIE;
    USART2->CR1 = (USART2->CR1 & ~USART_CR1_RE) | USART_CR1_TE;
    USART2->CR3 |= USART_CR3_EIE;

    LL_TIM_DisableCounter(TIM3);
    LL_TIM_SetCounter(TIM3, 0U);
    LL_TIM_SetAutoReload(TIM3, 1874U);
    TIM3->CR1 |= TIM_CR1_OPM;
    LL_TIM_ClearFlag_UPDATE(TIM3);
    LL_TIM_EnableIT_UPDATE(TIM3);

    LL_GPIO_ResetOutputPin(GPIOD, LL_GPIO_PIN_7);

    NVIC_SetPriority(DMA1_Stream5_IRQn, 6U);
    NVIC_SetPriority(DMA1_Stream6_IRQn, 6U);
    NVIC_SetPriority(USART2_IRQn, 6U);
    NVIC_SetPriority(TIM3_IRQn, 6U);
    NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    NVIC_EnableIRQ(DMA1_Stream6_IRQn);
    NVIC_EnableIRQ(USART2_IRQn);
    NVIC_EnableIRQ(TIM3_IRQn);
    return true;
}

static bool rs485_stm32_rx_enable(void *context, bool enabled)
{
    (void)context;
    if (!enabled) {
        LL_USART_DisableDMAReq_RX(USART2);
        if (!rs485_stm32_disable_stream(DMA1_Stream5)) return false;
        USART2->CR1 &= ~USART_CR1_RE;
        /* Preserve pending HT/TC flags for the caller's post-disable RX check. */
        return true;
    }

    /* RX re-arm is also called from USART TC ISR; never spin here. */
    uint32_t dma_status;
    uint32_t uart_status;
    bool preserve_pending;
    if ((DMA1_Stream5->CR & DMA_SxCR_EN) != 0U) return false;

    dma_status = DMA1->HISR & (RS485_DMA_RX_ERROR_FLAGS | RS485_DMA_RX_EVENT_FLAGS);
    uart_status = USART2->SR;
    preserve_pending = (dma_status != 0U) || ((uart_status & USART_SR_RXNE) != 0U);
    if (!preserve_pending) {
        DMA1->HIFCR = RS485_DMA_RX_CLEAR_FLAGS;
        {
            /* Clear stale RXNE / error state before opening the receive window. */
            volatile uint32_t status = USART2->SR;
            volatile uint32_t data = USART2->DR;
            (void)status;
            (void)data;
        }
        DMA1_Stream5->NDTR = 2U;
    } else if (dma_status == 0U) {
        DMA1_Stream5->NDTR = 2U;
    }
    DMA1_Stream5->CR |= DMA_SxCR_EN;
    LL_USART_EnableDMAReq_RX(USART2);
    USART2->CR1 |= USART_CR1_RE;
    return true;
}

static bool rs485_stm32_rx_line_idle(void *context)
{
    (void)context;
    return LL_GPIO_IsInputPinSet(GPIOA, LL_GPIO_PIN_3) != 0U;
}

static bool rs485_stm32_rx_dma_pending(void *context)
{
    const uint32_t dma_flags = DMA1->HISR &
        (RS485_DMA_RX_ERROR_FLAGS | RS485_DMA_RX_EVENT_FLAGS);
    (void)context;
    return (dma_flags != 0U) || ((USART2->SR & USART_SR_RXNE) != 0U);
}

static rs485_ll_rx_dma_event_t rs485_stm32_take_rx_dma_event(void *context, uint8_t *byte)
{
    const uint32_t status = DMA1->HISR;
    const bool half = (status & DMA_HISR_HTIF5) != 0U;
    const bool complete = (status & DMA_HISR_TCIF5) != 0U;
    (void)context;

    if ((status & RS485_DMA_RX_ERROR_FLAGS) != 0U) {
        DMA1->HIFCR = RS485_DMA_RX_CLEAR_FLAGS;
        return RS485_LL_RX_DMA_ERROR;
    }
    if (half && complete) {
        /* Two byte events accumulated before the ISR; their gap is unknowable. */
        DMA1->HIFCR = RS485_DMA_RX_CLEAR_FLAGS;
        return RS485_LL_RX_DMA_OVERRUN;
    }
    if (half) {
        DMA1->HIFCR = DMA_HIFCR_CHTIF5;
        __DMB();
        *byte = s_rx_buffer[0];
        return RS485_LL_RX_DMA_BYTE;
    }
    if (complete) {
        DMA1->HIFCR = DMA_HIFCR_CTCIF5;
        __DMB();
        *byte = s_rx_buffer[1];
        return RS485_LL_RX_DMA_BYTE;
    }
    return RS485_LL_RX_DMA_NONE;
}

static bool rs485_stm32_recover_rx_dma(void *context)
{
    uint32_t short_wait = 8U;
    (void)context;
    if ((USART2->CR1 & USART_CR1_RE) == 0U) return true;

    LL_USART_DisableDMAReq_RX(USART2);
    DMA1_Stream5->CR &= ~DMA_SxCR_EN;
    while (((DMA1_Stream5->CR & DMA_SxCR_EN) != 0U) && (short_wait > 0U)) {
        --short_wait;
    }
    if ((DMA1_Stream5->CR & DMA_SxCR_EN) != 0U) {
        USART2->CR1 &= ~USART_CR1_RE;
        return false;
    }

    DMA1->HIFCR = RS485_DMA_RX_CLEAR_FLAGS;
    DMA1_Stream5->NDTR = 2U;
    DMA1_Stream5->CR |= DMA_SxCR_EN;
    LL_USART_EnableDMAReq_RX(USART2);
    return true;
}

static bool rs485_stm32_start_tx_dma(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    if ((data == NULL) || (length == 0U) || (length > 256U) ||
        ((DMA1_Stream6->CR & DMA_SxCR_EN) != 0U)) {
        return false;
    }

    DMA1->HIFCR = RS485_DMA_TX_CLEAR_FLAGS;
    DMA1_Stream6->PAR = (uint32_t)(uintptr_t)&USART2->DR;
    DMA1_Stream6->M0AR = (uint32_t)(uintptr_t)data;
    DMA1_Stream6->NDTR = (uint32_t)length;
    s_tx_length = length;
    LL_USART_ClearFlag_TC(USART2);
    LL_USART_EnableDMAReq_TX(USART2);
    DMA1_Stream6->CR |= DMA_SxCR_EN;
    return true;
}

static bool rs485_stm32_take_tx_dma_event(void *context,
                                          bool *transfer_error,
                                          bool *data_started)
{
    const uint32_t status = DMA1->HISR;
    (void)context;
    if (((status & RS485_DMA_TX_EVENT_FLAGS) == 0U) &&
        ((status & RS485_DMA_TX_ERROR_FLAGS) == 0U)) {
        return false;
    }
    *transfer_error = (status & RS485_DMA_TX_ERROR_FLAGS) != 0U;
    *data_started = (s_tx_length != 0U) && (DMA1_Stream6->NDTR < s_tx_length);
    DMA1->HIFCR = RS485_DMA_TX_CLEAR_FLAGS;
    return true;
}

static void rs485_stm32_stop_tx_dma(void *context)
{
    uint32_t short_wait = 8U;
    (void)context;
    LL_USART_DisableDMAReq_TX(USART2);
    DMA1_Stream6->CR &= ~DMA_SxCR_EN;
    while (((DMA1_Stream6->CR & DMA_SxCR_EN) != 0U) && (short_wait > 0U)) {
        --short_wait;
    }
}

static void rs485_stm32_set_tc_irq_enabled(void *context, bool enabled)
{
    (void)context;
    if (enabled) {
        LL_USART_EnableIT_TC(USART2);
    } else {
        LL_USART_DisableIT_TC(USART2);
    }
}

static bool rs485_stm32_tc_pending(void *context)
{
    (void)context;
    return LL_USART_IsActiveFlag_TC(USART2) != 0U;
}

static void rs485_stm32_clear_tc(void *context)
{
    (void)context;
    LL_USART_ClearFlag_TC(USART2);
}

static bool rs485_stm32_uart_error_pending(void *context)
{
    (void)context;
    return (USART2->SR & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) != 0U;
}

static void rs485_stm32_clear_uart_errors(void *context)
{
    volatile uint32_t status;
    volatile uint32_t data;
    (void)context;
    status = USART2->SR;
    data = USART2->DR;
    (void)status;
    (void)data;
}

static void rs485_stm32_set_de(void *context, bool enabled)
{
    (void)context;
    if (enabled) {
        LL_GPIO_SetOutputPin(GPIOD, LL_GPIO_PIN_7);
    } else {
        LL_GPIO_ResetOutputPin(GPIOD, LL_GPIO_PIN_7);
    }
}

static void rs485_stm32_timer_start(void *context, uint16_t duration_us)
{
    (void)context;
    LL_TIM_DisableCounter(TIM3);
    LL_TIM_SetAutoReload(TIM3, (uint32_t)duration_us - 1U);
    LL_TIM_SetCounter(TIM3, 0U);
    LL_TIM_ClearFlag_UPDATE(TIM3);
    LL_TIM_EnableCounter(TIM3);
}

static void rs485_stm32_timer_stop(void *context)
{
    (void)context;
    LL_TIM_DisableCounter(TIM3);
    LL_TIM_ClearFlag_UPDATE(TIM3);
}

static bool rs485_stm32_timer_update_pending(void *context)
{
    (void)context;
    return LL_TIM_IsActiveFlag_UPDATE(TIM3) != 0U;
}

static void rs485_stm32_timer_update_clear(void *context)
{
    (void)context;
    LL_TIM_ClearFlag_UPDATE(TIM3);
}

static uint16_t rs485_stm32_timer_counter(void *context)
{
    (void)context;
    return (uint16_t)LL_TIM_GetCounter(TIM3);
}

static uint32_t rs485_stm32_irq_save(void *context)
{
    uint32_t state;
    (void)context;
    state = __get_PRIMASK();
    __disable_irq();
    return state;
}

static void rs485_stm32_irq_restore(void *context, uint32_t state)
{
    (void)context;
    __set_PRIMASK(state);
}

static const rs485_ll_port_t s_rs485_stm32_port = {
    .context = NULL,
    .configure = rs485_stm32_configure,
    .rx_enable = rs485_stm32_rx_enable,
    .rx_line_idle = rs485_stm32_rx_line_idle,
    .rx_dma_pending = rs485_stm32_rx_dma_pending,
    .take_rx_dma_event = rs485_stm32_take_rx_dma_event,
    .recover_rx_dma = rs485_stm32_recover_rx_dma,
    .start_tx_dma = rs485_stm32_start_tx_dma,
    .take_tx_dma_event = rs485_stm32_take_tx_dma_event,
    .stop_tx_dma = rs485_stm32_stop_tx_dma,
    .set_tc_irq_enabled = rs485_stm32_set_tc_irq_enabled,
    .tc_pending = rs485_stm32_tc_pending,
    .clear_tc = rs485_stm32_clear_tc,
    .uart_error_pending = rs485_stm32_uart_error_pending,
    .clear_uart_errors = rs485_stm32_clear_uart_errors,
    .set_de = rs485_stm32_set_de,
    .timer_start = rs485_stm32_timer_start,
    .timer_stop = rs485_stm32_timer_stop,
    .timer_update_pending = rs485_stm32_timer_update_pending,
    .timer_update_clear = rs485_stm32_timer_update_clear,
    .timer_counter = rs485_stm32_timer_counter,
    .irq_save = rs485_stm32_irq_save,
    .irq_restore = rs485_stm32_irq_restore
};

const rs485_ll_port_t *rs485_ll_stm32_port(void)
{
    return &s_rs485_stm32_port;
}
