#ifndef __RS485_H
#define __RS485_H

#include "stm32f10x.h"

/* RS485 使用 USART3：PB10 为发送脚，PB11 为接收脚。 */
#define RS485_USART                 USART3
#define RS485_USART_CLK             RCC_APB1Periph_USART3
#define RS485_USART_IRQn            USART3_IRQn
#define RS485_USART_IRQHandler      USART3_IRQHandler

#define RS485_GPIO                  GPIOB
#define RS485_GPIO_CLK              RCC_APB2Periph_GPIOB
#define RS485_TX_PIN                GPIO_Pin_10
#define RS485_RX_PIN                GPIO_Pin_11

#define RS485_EN_GPIO               GPIOC
#define RS485_EN_GPIO_CLK           RCC_APB2Periph_GPIOC
/* PC13 控制收发方向：高电平发送，低电平接收。 */
#define RS485_EN_PIN                GPIO_Pin_13

#define RS485_TX_MODE()             GPIO_SetBits(RS485_EN_GPIO, RS485_EN_PIN)
#define RS485_RX_MODE()             GPIO_ResetBits(RS485_EN_GPIO, RS485_EN_PIN)

void RS485_Init(uint32_t BaudRate);
void RS485_Send(const uint8_t *Data, uint16_t Length);

#endif
