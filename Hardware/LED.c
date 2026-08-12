#include "stm32f10x.h"                  // Device header

void LED_USB_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB,ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_1;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

}


void RGB_LED_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB,ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3,ENABLE);
	
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	TIM_InternalClockConfig(TIM3);
	
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 100-1;
    TIM_TimeBaseStructure.TIM_Prescaler = 36-1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM3,&TIM_TimeBaseStructure);
	
	TIM_OCInitTypeDef TIM_OCInitStructrue;
	TIM_OCStructInit(&TIM_OCInitStructrue);
	TIM_OCInitStructrue.TIM_OCMode=TIM_OCMode_PWM1;
	TIM_OCInitStructrue.TIM_OCPolarity=TIM_OCPolarity_High;
	TIM_OCInitStructrue.TIM_OutputState=TIM_OutputState_Enable;
	TIM_OCInitStructrue.TIM_Pulse=0;
			 		 
	TIM_OC1Init(TIM3,&TIM_OCInitStructrue);
	TIM_OC2Init(TIM3,&TIM_OCInitStructrue);
	TIM_OC3Init(TIM3,&TIM_OCInitStructrue);
					 
	TIM_Cmd(TIM3,ENABLE);

}

void RGB_LED1(uint8_t Light)
{
	TIM_SetCompare1(TIM3,Light);

}
void RGB_LED2(uint8_t Light)
{
	TIM_SetCompare2(TIM3,Light);

}
void RGB_LED3(uint8_t Light)
{
	TIM_SetCompare3(TIM3,Light);

}

void RGB_LED_SetMode(uint8_t Mode)
{
	switch (Mode)
	{
		case 0: RGB_LED1(0); RGB_LED2(0); RGB_LED3(0); break;
		case 1: RGB_LED1(100); RGB_LED2(0); RGB_LED3(0); break;
		case 2: RGB_LED1(0); RGB_LED2(100); RGB_LED3(0); break;
		case 3: RGB_LED1(0); RGB_LED2(0); RGB_LED3(100); break;
		case 4: RGB_LED1(100); RGB_LED2(100); RGB_LED3(0); break;
		case 5: RGB_LED1(100); RGB_LED2(0); RGB_LED3(100); break;
		case 6: RGB_LED1(0); RGB_LED2(100); RGB_LED3(100); break;
		case 7: RGB_LED1(100); RGB_LED2(100); RGB_LED3(100); break;
		default: break;
	}
}

void RGB_LED_EffectUpdate(uint8_t Mode, uint8_t Speed, uint16_t Phase)
{
	uint16_t Unit;
	uint16_t Stage;
	uint16_t Period;

	if (Mode < 8U || Mode > 10U)
	{
		return;
	}
	if (Speed == 0U)
	{
		Unit = 1000U;
	}
	else if (Speed == 1U)
	{
		Unit = 500U;
	}
	else
	{
		Unit = 250U;
	}

	if (Mode == 8U)
	{
		Period = Unit * 18U;
		Stage = (Phase % Period) / Unit;
		if (Stage == 0U || Stage == 2U || Stage == 4U)
		{
			RGB_LED1(100); RGB_LED2(0); RGB_LED3(0);
		}
		else if (Stage == 6U || Stage == 8U || Stage == 10U)
		{
			RGB_LED1(0); RGB_LED2(100); RGB_LED3(0);
		}
		else if (Stage == 12U || Stage == 14U || Stage == 16U)
		{
			RGB_LED1(0); RGB_LED2(0); RGB_LED3(100);
		}
		else
		{
			RGB_LED1(0); RGB_LED2(0); RGB_LED3(0);
		}
	}
	else if (Mode == 9U)
	{
		Period = Unit * 14U;
		Stage = (Phase % Period) / Unit;
		if (Stage == 0U || Stage == 6U)
		{
			RGB_LED1(100); RGB_LED2(0); RGB_LED3(0);
		}
		else if (Stage == 2U || Stage == 8U)
		{
			RGB_LED1(0); RGB_LED2(100); RGB_LED3(0);
		}
		else if (Stage == 4U || Stage == 10U)
		{
			RGB_LED1(0); RGB_LED2(0); RGB_LED3(100);
		}
		else if (Stage == 12U)
		{
			RGB_LED1(0); RGB_LED2(100); RGB_LED3(100);
		}
		else
		{
			RGB_LED1(0); RGB_LED2(0); RGB_LED3(0);
		}
	}
	else
	{
		Period = Unit * 7U;
		Stage = (Phase % Period) / Unit;
		switch (Stage)
		{
			case 0: RGB_LED1(100); RGB_LED2(0); RGB_LED3(0); break;
			case 1: RGB_LED1(0); RGB_LED2(100); RGB_LED3(0); break;
			case 2: RGB_LED1(0); RGB_LED2(0); RGB_LED3(100); break;
			case 3: RGB_LED1(100); RGB_LED2(100); RGB_LED3(0); break;
			case 4: RGB_LED1(100); RGB_LED2(0); RGB_LED3(100); break;
			case 5: RGB_LED1(0); RGB_LED2(100); RGB_LED3(100); break;
			default: RGB_LED1(100); RGB_LED2(100); RGB_LED3(100); break;
		}
	}
}

