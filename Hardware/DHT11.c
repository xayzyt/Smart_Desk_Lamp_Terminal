#include "stm32f10x.h"                  /* 芯片设备头文件 */
#include "DHT11.h"
#include "Delay.h"

void DHT11_IO_OUT(void)
{
	RCC_APB2PeriphClockCmd(DHT11_CLK_GPIO,ENABLE);
    
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Pin = DHT11_PIN;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA,&GPIO_InitStructure);

	
}

void DHT11_IO_IN(void)
{
	RCC_APB2PeriphClockCmd(DHT11_CLK_GPIO,ENABLE);
    
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin = DHT11_PIN;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA,&GPIO_InitStructure);

}

uint16_t DHT11_Ack(void)
{
	uint16_t ACK;
	DHT11_IO_OUT();
	DHT11_Data(0);
	Delay_ms(20);
	DHT11_Data(1);
	DHT11_IO_IN();
	Delay_us(40);
	ACK = DHT11_R_Data;
	Delay_us(100);
	return ACK;
}

uint8_t DHT11_Read_Bit(void)
{
	uint8_t Count = 0;
	while(DHT11_R_Data == 1 && Count<100){Count++;Delay_us(1);};
	Count=0;
	while(DHT11_R_Data == 0 && Count<100){Count++;Delay_us(1);};
	Count=0;
	Delay_us(40);
	if(DHT11_R_Data == 0)
	{
		return 0;
	}
	else
	{
		return 1;
	}
}

uint8_t DHT11_Read_Byte(void)
{
	uint8_t i,Data = 0;
	for(i = 0;i<8;i++)
	{
		Data <<=1;
		Data|=DHT11_Read_Bit();
	}
	return Data;
}

void Get_DHT11_Data(uint8_t *humidity_integer,uint8_t *humidity_decimal,uint8_t *temperature_integer,uint8_t *temperature_decimal)
{
	uint8_t DHT11_Buf[5];
	uint8_t i;
	
	DHT11_Ack();
	for(i = 0;i<5;i++)
	{
		DHT11_Buf[i] = DHT11_Read_Byte();
	}
	if(DHT11_Buf[0]+DHT11_Buf[1]+DHT11_Buf[2]+DHT11_Buf[3]==DHT11_Buf[4])
	{
		*humidity_integer = DHT11_Buf[0];
		*humidity_decimal = DHT11_Buf[1];
		*temperature_integer = DHT11_Buf[2];
		*temperature_decimal = DHT11_Buf[3];
	}
}













