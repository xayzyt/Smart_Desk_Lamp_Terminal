#include "stm32f10x.h"                  // Device header
#include "Key.h"
#include "OLED.h"
#include "LED.h"
//每一毫秒进一次中断
//ARR = 1000,PSC = 72-1
void time1_Init(uint16_t ARR,uint16_t PSC)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1,ENABLE);

	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = ARR;
    TIM_TimeBaseStructure.TIM_Prescaler = PSC;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM1,&TIM_TimeBaseStructure);

	TIM_ClearFlag(TIM1,TIM_FLAG_Update);
	TIM_ITConfig(TIM1,TIM_IT_Update,ENABLE);
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = TIM1_UP_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_Init(&NVIC_InitStructure);
	
	TIM_Cmd(TIM1,ENABLE);
	
}
	
//uint16_t GB_Count = 0;
//uint8_t  GB_Radius = 1;
uint8_t LED_Count = 0;
extern uint8_t return_dangwei;
uint16_t return_rgb_led_count = 0;
uint8_t rgb_led_state = 0;
extern uint8_t stu_mode_gb;
extern int16_t stu_time_buf[3];
uint16_t stu_count = 1000;//学习时间变量
extern uint8_t stu_time_stop;
uint16_t stu_zdy_count = 1000;
extern int16_t stu_time_zdy_buf[3];
void TIM1_UP_IRQHandler(void)
{
	if(TIM_GetFlagStatus(TIM1,TIM_IT_Update) == SET)
	{
		TIM_ClearITPendingBit(TIM1,TIM_IT_Update);
		Key_Scan();
		
		if(stu_mode_gb ==0||stu_mode_gb ==1||stu_mode_gb ==2||stu_mode_gb ==3)
		{
			stu_count--;
			if(stu_count==0)
			{
				stu_count=1000;
				stu_time_buf[2]--;
				if(stu_time_buf[2]==0)
				{
					stu_time_buf[2] = 59;
					stu_time_buf[1]--;
					if(stu_time_buf[1]==0)
					{
						stu_time_buf[0]--;
						stu_time_buf[1]=59;
						if(stu_time_buf[0]==0&&stu_time_buf[1]==0&&stu_time_buf[2]==0)
						{
							stu_time_buf[0] = 0;
							stu_time_buf[1] = 59;
							stu_time_buf[2] = 59;
							stu_mode_gb = 4;
						}
					}
				}
			}
		}
		//自定义时间调节
		if(stu_time_stop == 1)
		{
			stu_zdy_count--;
			if(stu_zdy_count ==0)
			{
				stu_zdy_count = 1000;
				stu_time_zdy_buf[2]--;
				if(stu_time_zdy_buf[2]==0)
				{
					stu_time_zdy_buf[2] = 59;
					stu_time_zdy_buf[1]--;
					if(stu_time_zdy_buf[1]==0)
					{
						stu_time_zdy_buf[1] =59;
						stu_time_zdy_buf[0]--;
						if(stu_time_zdy_buf[0] ==0)
						{
							stu_time_stop = 0;
						}
					}
				}
			}
		}
		else
		{
			
		}
		//IO口模拟PWM波形（usbled）
		LED_Count++;
		if(LED_Count>3)
		{
			LED_Count = 0;
		}
		if(return_dangwei ==1)
		{
			if(LED_Count==0)
			{
				LED2(1);
			}
			else
			{
				LED2(0);
			}
		}
		else if(return_dangwei ==2)
		{
			if(LED_Count==0 || LED_Count==2)
			{
				LED2(1);
			}
			else
			{
				LED2(0);
			}
		}
		else if(return_dangwei ==3)
		{
			if(LED_Count==3)
			{
				LED2(0);
			}
			else
			{
				LED2(1);
			}
		}
		
		//三色灯计数间隔
		
		if(rgb_led_state ==0 )			//闪烁灯
		{
			return_rgb_led_count++;
			if(return_rgb_led_count>18000)
			{
				return_rgb_led_count = 0;
				rgb_led_state = 1;
			}
		}
		else if(rgb_led_state ==1)		//循环闪灯
		{
			return_rgb_led_count++;
			if(return_rgb_led_count>14000)
			{
				return_rgb_led_count = 0;
				rgb_led_state = 2;
			}
		}
		else if(rgb_led_state ==2)		//循环灯
		{
			return_rgb_led_count++;
			if(return_rgb_led_count>7000)
			{
				return_rgb_led_count = 0;
				rgb_led_state = 3;
			}
		}
		
		//动态光标逻辑
//		GB_Count++;
//		if(GB_Count>0 && GB_Count <=1000)
//		{
//			GB_Radius = 1;
//			if(GB_Count ==500)
//			{
//				OLED_Clear();
//			}
//		}
//		else if(GB_Count>1000 && GB_Count <=2000)
//		{
//			GB_Radius = 2;
//			if(GB_Count ==1500)
//			{
//				OLED_Clear();
//			}
//		
//		}
//		else if(GB_Count>2000 && GB_Count <=3000)
//		{
//			GB_Radius = 3;
//			if(GB_Count ==2500)
//			{
//				OLED_Clear();
//			}
//		
//		}
//		else if(GB_Count > 3000)
//			{
//				GB_Count = 0;
//			}

		
			
	}
}

