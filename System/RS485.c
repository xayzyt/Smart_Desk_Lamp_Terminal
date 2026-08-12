#include "RS485.h"

void RS485_Init(uint32_t BaudRate)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;

	/* 配置 USART3 的复用引脚、收发方向控制脚，并默认进入接收状态。 */
	RCC_APB2PeriphClockCmd(RS485_GPIO_CLK | RS485_EN_GPIO_CLK, ENABLE);
	RCC_APB1PeriphClockCmd(RS485_USART_CLK, ENABLE);

	GPIO_InitStructure.GPIO_Pin = RS485_TX_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(RS485_GPIO, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = RS485_RX_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(RS485_GPIO, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = RS485_EN_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(RS485_EN_GPIO, &GPIO_InitStructure);
	RS485_RX_MODE();

	USART_InitStructure.USART_BaudRate = BaudRate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(RS485_USART, &USART_InitStructure);
	USART_Cmd(RS485_USART, ENABLE);
}

void RS485_Send(const uint8_t *Data, uint16_t Length)
{
	uint16_t i;

	/* 发送前切换到发送模式；最后等待 TC，确保停止位发送完成后再切回接收。 */
	RS485_TX_MODE();
	for (i = 0; i < Length; i++)
	{
		while (USART_GetFlagStatus(RS485_USART, USART_FLAG_TXE) == RESET)
		{
		}
		USART_SendData(RS485_USART, Data[i]);
	}

	while (USART_GetFlagStatus(RS485_USART, USART_FLAG_TC) == RESET)
	{
	}
	RS485_RX_MODE();
}
