#include "stm32f10x.h"                  /* 芯片设备头文件 */
#include "Delay.h"

/* TIM4 每个计数为 10us，40ms 足以覆盖 HC-SR04 的最大 Echo 脉宽。 */
#define HCSR04_ECHO_TIMEOUT_TICKS 4000U

void HC_SR04_IO_Init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB,ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4,ENABLE);
    
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB,&GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    
    GPIO_Init(GPIOB,&GPIO_InitStructure);
    
    TIM_InternalClockConfig(TIM4);
    
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 10000;
    TIM_TimeBaseStructure.TIM_Prescaler = 720-1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    
    TIM_TimeBaseInit(TIM4,&TIM_TimeBaseStructure);
}

void TIM4_ON(void)
{
    TIM_Cmd(TIM4,ENABLE);
}

void TIM4_OFF(void)
{
    TIM_Cmd(TIM4,DISABLE);
}

uint32_t Get_Count(void)
{
    uint32_t T;
    T = TIM_GetCounter(TIM4) * 10;
    TIM_SetCounter(TIM4,0);
    return T;
}    

float Get_Distance(void)
{
    uint32_t T;
    float measured_distance_cm = 0;
    
    GPIO_ResetBits(GPIOB,GPIO_Pin_6);
    
    GPIO_SetBits(GPIOB,GPIO_Pin_6);
    Delay_us(10);
    GPIO_ResetBits(GPIOB,GPIO_Pin_6);
    
	TIM_SetCounter(TIM4,0);
	TIM4_ON();
    while(GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_7) == 0)
    {
		if(TIM_GetCounter(TIM4) >= HCSR04_ECHO_TIMEOUT_TICKS)
		{
			TIM4_OFF();
			TIM_SetCounter(TIM4,0);
			return -1.0f;
		}
    }
	TIM_SetCounter(TIM4,0);
    while(GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_7) == 1)
    {
		if(TIM_GetCounter(TIM4) >= HCSR04_ECHO_TIMEOUT_TICKS)
		{
			TIM4_OFF();
			TIM_SetCounter(TIM4,0);
			return -1.0f;
		}
    }
    TIM4_OFF();
    
    T = Get_Count();
    measured_distance_cm = (T * 34.2)/200.0;
    return measured_distance_cm / 10;
}
