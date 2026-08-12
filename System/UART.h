#ifndef __UART_H
#define __UART_H

#include "stm32f10x.h"

void USART2_Init(uint32_t BaudRate);
void SendByte(uint8_t Byte);
void SendArray(uint8_t *Array,uint16_t length);

extern volatile uint8_t usart2_buf[2];
extern volatile uint8_t usart2_cnt;

#endif
