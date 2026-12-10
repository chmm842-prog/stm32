#ifndef RS485_LL_PORT_H
#define RS485_LL_PORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    RS485_LL_RX_DMA_NONE = 0,
    RS485_LL_RX_DMA_BYTE,
    RS485_LL_RX_DMA_OVERRUN,
    RS485_LL_RX_DMA_ERROR
} rs485_ll_rx_dma_event_t;
typedef struct {
    void *context;
    bool (*configure)(void *, uint8_t *, size_t);
    bool (*rx_enable)(void *, bool);
    bool (*rx_line_idle)(void *);
    bool (*rx_dma_pending)(void *);
    rs485_ll_rx_dma_event_t (*take_rx_dma_event)(void *, uint8_t *);
    bool (*recover_rx_dma)(void *);
    bool (*start_tx_dma)(void *, const uint8_t *, size_t);
    bool (*take_tx_dma_event)(void *, bool *, bool *);
    void (*stop_tx_dma)(void *);
    void (*set_tc_irq_enabled)(void *, bool);
    bool (*tc_pending)(void *);
    void (*clear_tc)(void *);
    bool (*uart_error_pending)(void *);
    void (*clear_uart_errors)(void *);
    void (*set_de)(void *, bool);
    void (*timer_start)(void *, uint16_t);
    void (*timer_stop)(void *);
    bool (*timer_update_pending)(void *);
    void (*timer_update_clear)(void *);
    uint16_t (*timer_counter)(void *);
    uint32_t (*irq_save)(void *);
    void (*irq_restore)(void *, uint32_t);
} rs485_ll_port_t;
#ifdef __cplusplus
}
#endif
#endif
