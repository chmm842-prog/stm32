#ifndef TEST_MOCK_MAIN_H
#define TEST_MOCK_MAIN_H

void mock_disable_irq(void);
void Error_Handler(void);
#define __disable_irq() mock_disable_irq()
#define __DMB() do { } while (0)

#endif
