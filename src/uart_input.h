#ifndef UART_INPUT_H
#define UART_INPUT_H

#include <stdint.h>

void    uart_input_init(void);
void    uart_input_poll(uint32_t now_ms);
uint8_t uart_input_buttons(uint32_t now_ms);

#endif /* UART_INPUT_H */
