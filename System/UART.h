#ifndef __UART_H
#define __UART_H

void USART2_Init(uint32_t BaudRate);
void SendByte(uint8_t Byte);
void SendArray(uint8_t *Array,uint16_t length);
#endif
