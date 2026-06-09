#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "IIC.h"


void IIC_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_14 | GPIO_Pin_15;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);
	
	GPIO_SetBits(GPIOC, GPIO_Pin_14 | GPIO_Pin_15);
}
void IIC_Start(void)
{
    IIC_SDA(1);
	Delay_us(5);
	IIC_SCL(1);
    Delay_us(5);
    IIC_SDA(0);
	Delay_us(5);
	IIC_SCL(0);
    Delay_us(5);
}
void IIC_Stop(void)
{
    IIC_SDA(0);
	Delay_us(5);
	IIC_SCL(1);
    Delay_us(5);
    IIC_SDA(1);
    Delay_us(5);
}

void IIC_SendByte(uint8_t Byte)
{
	uint8_t i;
	for (i = 0; i < 8; i ++)
	{
		IIC_SDA(Byte & (0x80 >> i));
		Delay_us(5);
		IIC_SCL(1);
		Delay_us(5);
		IIC_SCL(0);
		Delay_us(5);
	}
}

uint8_t IIC_ReceiveByte(void)
{
	uint8_t i, Byte = 0x00;
	IIC_SDA(1);
	Delay_us(5);
	for (i = 0; i < 8; i ++)
	{
		IIC_SCL(1);
		Delay_us(5);
		if (IIC_R==1){Byte |= (0x80 >> i);}
		Delay_us(5);
		IIC_SCL(0);
		Delay_us(5);
	}
	return Byte;
}

void IIC_SendAck(uint8_t AckBit)
{
	IIC_SDA(AckBit);
	Delay_us(5);
	IIC_SCL(1);
	Delay_us(5);
	IIC_SCL(0);
	Delay_us(5);
}

uint8_t IIC_ReceiveAck(void)
{
	uint8_t AckBit;
	IIC_SDA(1);
	Delay_us(5);
	IIC_SCL(1);
	Delay_us(5);
	AckBit = IIC_R;
	IIC_SCL(0);
	Delay_us(5);
	return AckBit;
}
