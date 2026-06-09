#include "stm32f10x.h"                  // Device header

#include "Key.h"
uint8_t Key_Num;
void Key_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB,ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB,&GPIO_InitStructure);
	
	GPIO_SetBits(GPIOB,GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15);
	
}

uint8_t Get_KeyNum(void)
{
	if(KEY1 == 0)
	{
		return 1;
	}
	else if(KEY2 == 0)
	{
		return 2;
	}
	else if(KEY3 == 0)
	{
		return 3;
	}
	else if(KEY4 == 0)
	{
		return 4;
	}
	else
	{
		return 0;
	}
	
}

uint8_t Get_Key(void)
{
	uint8_t Temp;
	if(Key_Num)
	{
		Temp = Key_Num;
		Key_Num = 0;
		return Temp;
	}
	else
	{
		return 0;
	}
}

void Key_Scan(void)
{
	static uint8_t Count;
	static uint8_t Cstate,Pstate;
	Count++;
	if(Count >=20)
	{
		Count = 0;
		Pstate = Cstate;
		Cstate = Get_KeyNum();
		if(Cstate ==0 && Pstate!=0)
		{
			Key_Num = Pstate;
		}
	}
}

