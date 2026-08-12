#include "stm32f10x.h"
#include "Key.h"
#include "LED.h"

uint8_t lighting_pwm_phase = 0;
extern volatile uint8_t lighting_level;
volatile uint16_t rgb_indicator_phase = 0;
volatile uint32_t sensor_cache_tick = 0;
volatile uint8_t rgb_indicator_effect_state = 0;
extern volatile uint8_t rgb_indicator_mode;
extern volatile uint8_t rgb_indicator_speed;
extern volatile uint8_t work_timer_preset_index;
extern volatile int16_t work_timer_remaining[3];
uint16_t work_timer_tick_count = 1000;
extern volatile uint8_t custom_timer_running;
uint16_t custom_timer_tick_count = 1000;
extern volatile int16_t custom_timer_remaining[3];

/* TIM1 提供 1 ms 系统节拍，用于按键扫描、计时与软件 PWM。 */
void Timebase_TIM1_Init(uint16_t arr, uint16_t psc)
{
	TIM_TimeBaseInitTypeDef time_base;
	NVIC_InitTypeDef nvic;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);
	time_base.TIM_ClockDivision = TIM_CKD_DIV1;
	time_base.TIM_CounterMode = TIM_CounterMode_Up;
	time_base.TIM_Period = arr;
	time_base.TIM_Prescaler = psc;
	time_base.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM1, &time_base);
	TIM_ClearFlag(TIM1, TIM_FLAG_Update);
	TIM_ITConfig(TIM1, TIM_IT_Update, ENABLE);

	nvic.NVIC_IRQChannel = TIM1_UP_IRQn;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	nvic.NVIC_IRQChannelPreemptionPriority = 0;
	nvic.NVIC_IRQChannelSubPriority = 0;
	NVIC_Init(&nvic);
	TIM_Cmd(TIM1, ENABLE);
}

void TIM1_UP_IRQHandler(void)
{
	if (TIM_GetFlagStatus(TIM1, TIM_IT_Update) == SET)
	{
		TIM_ClearITPendingBit(TIM1, TIM_IT_Update);
		sensor_cache_tick++;
		Key_Scan();

		/* 预设作业计时索引 0~3 表示运行状态；索引 4 表示计时到期。 */
		if (work_timer_preset_index <= 3U)
		{
			work_timer_tick_count--;
			if (work_timer_tick_count == 0U)
			{
				work_timer_tick_count = 1000U;
				work_timer_remaining[2]--;
				if (work_timer_remaining[2] == 0)
				{
					work_timer_remaining[2] = 59;
					work_timer_remaining[1]--;
					if (work_timer_remaining[1] == 0)
					{
						work_timer_remaining[0]--;
						work_timer_remaining[1] = 59;
						if (work_timer_remaining[0] == 0 && work_timer_remaining[1] == 0 && work_timer_remaining[2] == 0)
						{
							work_timer_remaining[0] = 0;
							work_timer_remaining[1] = 59;
							work_timer_remaining[2] = 59;
							work_timer_preset_index = 4;
						}
					}
				}
			}
		}

		if (custom_timer_running == 1U)
		{
			custom_timer_tick_count--;
			if (custom_timer_tick_count == 0U)
			{
				custom_timer_tick_count = 1000U;
				custom_timer_remaining[2]--;
				if (custom_timer_remaining[2] == 0)
				{
					custom_timer_remaining[2] = 59;
					custom_timer_remaining[1]--;
					if (custom_timer_remaining[1] == 0)
					{
						custom_timer_remaining[1] = 59;
						custom_timer_remaining[0]--;
						if (custom_timer_remaining[0] == 0)
						{
							custom_timer_running = 0;
						}
					}
				}
			}
		}

		/* 四相软件 PWM 实现照明档位 1~3；档位 0 和 4 直接设置输出。 */
		lighting_pwm_phase++;
		if (lighting_pwm_phase > 3U)
		{
			lighting_pwm_phase = 0U;
		}
		if (lighting_level == 1U)
		{
			LED2(lighting_pwm_phase == 0U);
		}
		else if (lighting_level == 2U)
		{
			LED2(lighting_pwm_phase == 0U || lighting_pwm_phase == 2U);
		}
		else if (lighting_level == 3U)
		{
			LED2(lighting_pwm_phase != 3U);
		}

		/* 动态 RGB 指示模式共用同一相位计数器，保证各控制来源行为一致。 */
		if (rgb_indicator_mode >= 8U)
		{
			rgb_indicator_phase++;
			RGB_LED_EffectUpdate(rgb_indicator_mode, rgb_indicator_speed, rgb_indicator_phase);
		}
	}
}
