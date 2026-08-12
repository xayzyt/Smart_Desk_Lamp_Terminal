#include "stm32f10x.h"                  /* 芯片设备头文件 */
#include "Delay.h"
#include "OLED.h"
#include "HCSR04.h"
#include "DHT11.h"
#include "BH1750.h"
#include "IIC.h"
#include "UART.h"
#include "Modbus_RTU.h"
#include "Key.h"
#include "Time.h"
#include "RTC.h"
#include "main.h"
#include "BEEP.h"
#include "HC_SR501.h"
#include "LED.h"
#include "stdio.h"
#include "stdlib.h"
/* 主循环、TIM1 中断和 Modbus 共用的界面状态、传感器缓存与执行器状态。 */
uint8_t main_menu_cursor_y[3] = {25, 41, 57};
uint8_t lighting_menu_cursor_y[4] = {21, 29, 38, 46};
uint8_t ui_page_active = 0;
uint8_t lighting_channel1_state = 0;
volatile uint8_t auxiliary_lighting_state = 0;
volatile uint8_t lighting_level = 0;
float ambient_lux;
float proximity_distance_cm;
uint8_t lighting_settings_page_active = 0;
volatile uint8_t rgb_indicator_mode = 0;
extern volatile uint8_t rgb_indicator_effect_state;
extern volatile uint16_t rgb_indicator_phase;
volatile uint8_t rgb_indicator_speed = 0;

/* RTC 编辑缓冲区保存十进制数字，写入 DS1302 前转换为 BCD 编码。 */
int16_t rtc_date_bcd[3] = {0, 1, 1};
int16_t rtc_time_bcd[3] = {0, 0, 0};
uint8_t rtc_edit_field_index = 0;
uint8_t rtc_edit_cursor_x[6] = {41, 65, 89, 25, 49, 73};
uint8_t rtc_edit_cursor_y[2] = {34, 50};

/* 作业计时状态由主循环与 TIM1 共享；TIM1 每秒递减正在运行的倒计时。 */
volatile uint8_t work_timer_preset_index = 0;
uint8_t work_timer_preset_page_active = 0;
uint8_t work_timer_custom_page_active = 0;
volatile int16_t work_timer_remaining[3] = {0, 59, 59};
uint8_t custom_timer_edit_index = 0;
volatile int16_t custom_timer_remaining[3] = {0, 59, 59};
uint8_t custom_timer_cursor_x[3] = {32, 56, 80};
uint8_t work_timer_running_page_active = 0;
volatile uint8_t custom_timer_running = 0;
uint8_t warning_repeat_counter = 0;

/* 每次只采集一种传感器，三种传感器约每 1.2 秒各更新一次缓存。 */
#define SENSOR_CACHE_STEP_MS 400U

/* 将十进制整数先转成字符串，再按十六进制文本解析。 */
int decimal_digits_to_bcd(int decimal_digits)
{
    char decimal_string[20];
    sprintf(decimal_string, "%d", decimal_digits);  /* 转为字符串 */
    return (int)strtol(decimal_string, NULL, 16);  /* 十六进制转十进制 */
}



void Lighting_Set_Channel1(uint8_t state)
{
	/* 照明通道1只有开/关两种状态，统一由此函数更新状态变量和 GPIO。 */
	if (state != 0U)
	{
		lighting_channel1_state = 1U;
	}
	else
	{
		lighting_channel1_state = 0U;
	}
	LED1(lighting_channel1_state);
}

void Lighting_Set_Level(uint8_t level)
{
	/* 照明通道2支持 0~4 档；当前硬件仅在 0 档和 4 档切换输出电平。 */
	if (level > 4U)
	{
		level = 4U;
	}
	lighting_level = level;
	if (level == 0U)
	{
		LED2(0);
	}
	else if (level == 4U)
	{
		LED2(1);
	}
}

void Lighting_Set_Auxiliary(uint8_t state)
{
	/* 辅助照明开关控制，同时保留状态供 Modbus 读取。 */
	if (state != 0U)
	{
		auxiliary_lighting_state = 1U;
	}
	else
	{
		auxiliary_lighting_state = 0U;
	}
	LED3(auxiliary_lighting_state);
}

void Indicator_Set_RGBMode(uint8_t mode)
{
	/* 0~7 为固定颜色，8~10 为动态效果；超出范围时回到关闭模式。 */
	if (mode > 10U)
	{
		mode = 0U;
	}
	rgb_indicator_mode = mode;
	rgb_indicator_phase = 0U;
	if (mode >= 8U)
	{
		rgb_indicator_effect_state = mode - 8U;
	}
	else
	{
		rgb_indicator_effect_state = 0U;
	}
	if (mode < 8U)
	{
		RGB_LED_SetMode(mode);
	}
	else
	{
		RGB_LED_EffectUpdate(mode, rgb_indicator_speed, 0U);
	}
}

void Indicator_Set_RGBSpeed(uint8_t speed)
{
	/* RGB 动态效果速度范围为 0~2，修改速度后从当前效果起点重新计时。 */
	if (speed > 2U)
	{
		speed = 2U;
	}
	rgb_indicator_speed = speed;
	rgb_indicator_phase = 0U;
}

static void Sensor_Cache_Update(void)
{
	static uint32_t LastUpdateTick = 0U;
	static uint8_t SensorStep = 0U;
	uint32_t CurrentTick = sensor_cache_tick;
	float measured_distance_cm;

	/* 无符号减法可以正确处理 32 位毫秒计数回绕。 */
	if ((uint32_t)(CurrentTick - LastUpdateTick) < SENSOR_CACHE_STEP_MS)
	{
		return;
	}
	LastUpdateTick = CurrentTick;

	/* 分散阻塞式采集，避免三个传感器在同一轮主循环连续占用 CPU。 */
	if (SensorStep == 0U)
	{
		ambient_lux = Get_BH1750();
	}
	else if (SensorStep == 1U)
	{
		/* DHT11 校验失败时不会改写参数，因此会保留最近一次有效值。 */
		Get_DHT11_Data(&humidity_integer, &humidity_decimal, &temperature_integer, &temperature_decimal);
	}
	else
	{
		measured_distance_cm = Get_Distance();
		/* 超时返回负数时保留上一次有效缓存，供界面和 Modbus 继续读取。 */
		if (measured_distance_cm >= 0.0f)
		{
			proximity_distance_cm = measured_distance_cm;
		}
	}

	SensorStep++;
	if (SensorStep >= 3U)
	{
		SensorStep = 0U;
	}
}

int main(void)
{

	uint8_t Key_Num;
	uint8_t i = 0;								/*主界面光标位置变量 */
	uint8_t j = 0;								/*灯界面光标位置变量 */
	/* 外设初始化顺序：传感器/显示、串口协议、时钟定时器和灯光输出。 */
	IIC_Init();
	HC_SR04_IO_Init();
	OLED_Init();
	USART2_Init(9600);
	Modbus_RTU_Init();
	DS1302_Init();
	Timebase_TIM1_Init(1000U - 1U, 72U - 1U);
	Key_Init();
	BEEP_Init();
	HC_SR501_Init();
    DS1302_Data_Set(0x00,0x00,0x12,0x01,0x01,0x26);
	LED_USB_Init();
	RGB_LED_Init();
	
	/* 裸机主循环调度顺序：协议响应 -> 传感器缓存 -> 按键与当前页面。 */
	while(1)
	{
		/* Modbus 必须在主循环持续轮询，及时处理串口中断封存的完整帧。 */
		Modbus_Poll();
		Sensor_Cache_Update();
		Key_Num = Get_Key();
		
		switch(Key_Num)
		{
			case 0:
				/* 无本地按键时刷新时间、处理远程控制命令并显示主界面。 */
				DS1302_Read_GetTime();
				/* USART2 命令字节保持原有照明控制行为。 */
				if(usart2_buf[1]==0x01){usart2_buf[1] =0x00;Lighting_Set_Auxiliary(1);}
				else if(usart2_buf[1]==0x02){usart2_buf[1] =0x00;Lighting_Set_Auxiliary(0);}
				else if(usart2_buf[1]==0x03){usart2_buf[1] =0x00;Lighting_Set_Level(1);}
				else if(usart2_buf[1]==0x04){usart2_buf[1] =0x00;if(lighting_level>0U)Lighting_Set_Level(lighting_level-1U);}
				else if(usart2_buf[1]==0x05){usart2_buf[1] =0x00;if(lighting_level<3U)Lighting_Set_Level(lighting_level+1U);}
				if(lighting_level==0)
				{
					LED2(0);
				}
				else if(lighting_level==4)
				{
					LED2(1);
				}
				else if(usart2_buf[1]==0x06){Lighting_Set_Level(0);usart2_buf[1] =0x00;}
				else if(usart2_buf[1]==0x09){Lighting_Set_Level(4);Lighting_Set_Channel1(1);Indicator_Set_RGBMode(1);Lighting_Set_Auxiliary(1);usart2_buf[1] =0x00;}/*打开所有灯 */
				else if(usart2_buf[1]==0x0A){Lighting_Set_Level(0);Lighting_Set_Channel1(0);Indicator_Set_RGBMode(0);Lighting_Set_Auxiliary(0);usart2_buf[1] =0x00;}/*关闭所有灯 */
				
				
				OLED_ShowString(24,1,"-  -",OLED_6X8);
				OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
				OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
				OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
				OLED_ShowString(90,1,":  :",OLED_6X8);
				OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
				OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
				OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
				
			
			
				OLED_ShowString(35,17,"WORK TIMER",OLED_6X8);
				OLED_ShowString(35,33,"SET RTC",OLED_6X8);
				OLED_ShowString(35,49,"ENV DATA",OLED_6X8);
				OLED_ShowString(1,56,"OK",OLED_6X8);
				OLED_ShowString(116,56,"BK",OLED_6X8);
				
				OLED_DrawCircle(28,main_menu_cursor_y[i],3,OLED_FILLED);
				OLED_Update();
/* 作业计时菜单。 */
				while(ui_page_active == 1 && i ==0)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					switch(Key_Num)
					{
						case 0:
							
							DS1302_Read_GetTime();
							OLED_ShowString(24,1,"-  -",OLED_6X8);
							OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
							OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
							OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
							OLED_ShowString(90,1,":  :",OLED_6X8);
							OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
							OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
							OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
						
							
							OLED_ShowString(1,56,"OK",OLED_6X8);
							OLED_ShowString(116,56,"BK",OLED_6X8);
							OLED_ShowString(28,17,"PRESET TIMER",OLED_6X8);


							if(work_timer_preset_index == 0)
							{
								OLED_DrawCircle(35,41,2,OLED_FILLED);
								OLED_ShowString(40,33,"1",OLED_8X16);
								OLED_ShowString(40,49,"2",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(work_timer_preset_index == 1)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"1",OLED_8X16);
								OLED_ShowString(40,49,"2",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(work_timer_preset_index == 2)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"2",OLED_8X16);
								OLED_ShowString(40,49,"3",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(work_timer_preset_index == 3)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"3",OLED_8X16);
								OLED_ShowString(40,49,"5",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							while(work_timer_preset_page_active == 1)
							{
								Modbus_Poll();
								Sensor_Cache_Update();
								OLED_Clear();
								Key_Num = Get_Key();
								switch(Key_Num)
								{
									case 0:
										DS1302_Read_GetTime();
									
										OLED_ShowString(24,1,"-  -",OLED_6X8);
										OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
										OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
										OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
										OLED_ShowString(90,1,":  :",OLED_6X8);
										OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
										OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
										OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
										OLED_ShowString(1,56,"OK",OLED_6X8);
										OLED_ShowString(116,56,"BK",OLED_6X8);
										
										
										if(work_timer_preset_index == 0)
										{
											OLED_Clear();
											OLED_ShowString(40,17,"TIME LEFT",OLED_6X8);
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,work_timer_remaining[0],2,OLED_8X16);
											OLED_ShowNum(64,33,work_timer_remaining[1],2,OLED_8X16);
											OLED_ShowNum(88,33,work_timer_remaining[2],2,OLED_8X16);
											OLED_Update();
											if(work_timer_remaining[0] == 0&&work_timer_remaining[1]==4&&work_timer_remaining[2]==59)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_timer_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(proximity_distance_cm <10)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_proximity_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(ambient_lux>3000)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_high_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											if(ambient_lux<300)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_low_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											
										}
										else if(work_timer_preset_index == 1)
										{
											OLED_Clear();
											OLED_ShowString(40,17,"TIME LEFT",OLED_6X8);
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,work_timer_remaining[0]+1,2,OLED_8X16);
											OLED_ShowNum(64,33,work_timer_remaining[1],2,OLED_8X16);
											OLED_ShowNum(88,33,work_timer_remaining[2],2,OLED_8X16);
											OLED_Update();
											if(work_timer_remaining[0] == 0&&work_timer_remaining[1]==4&&work_timer_remaining[2]==59)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_timer_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(proximity_distance_cm <10)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_proximity_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(ambient_lux>3000)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_high_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											if(ambient_lux<300)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_low_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
										}
										else if(work_timer_preset_index == 2)
										{
											OLED_Clear();
											OLED_ShowString(40,17,"TIME LEFT",OLED_6X8);
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,work_timer_remaining[0]+2,2,OLED_8X16);
											OLED_ShowNum(64,33,work_timer_remaining[1],2,OLED_8X16);
											OLED_ShowNum(88,33,work_timer_remaining[2],2,OLED_8X16);
											OLED_Update();
											if(work_timer_remaining[0] == 0&&work_timer_remaining[1]==4&&work_timer_remaining[2]==59)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_timer_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(proximity_distance_cm <10)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_proximity_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(ambient_lux>3000)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_high_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											if(ambient_lux<300)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_low_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											
										}
										else if(work_timer_preset_index == 3)
										{
											OLED_Clear();
											OLED_ShowString(40,17,"TIME LEFT",OLED_6X8);
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,work_timer_remaining[0]+4,2,OLED_8X16);
											OLED_ShowNum(64,33,work_timer_remaining[1],2,OLED_8X16);
											OLED_ShowNum(88,33,work_timer_remaining[2],2,OLED_8X16);
											OLED_Update();
											if(work_timer_remaining[0] == 0&&work_timer_remaining[1]==4&&work_timer_remaining[2]==59)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_timer_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(proximity_distance_cm <10)
											{
												if(warning_repeat_counter ==0)
												{
												SendArray(voice_frame_proximity_warning,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter = 0;
												}
											}
											if(ambient_lux>3000)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_high_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
											if(ambient_lux<300)
											{
												if(warning_repeat_counter==0)
												{
												SendArray(voice_frame_low_illuminance,9);
												}
												warning_repeat_counter++;
												if(warning_repeat_counter>20)
												{
													warning_repeat_counter =0;
												}
											}
										}
										else if(work_timer_preset_index == 4)
										{
											OLED_Clear();
											OLED_ShowString(40,17,"TIME LEFT",OLED_6X8);
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,0,2,OLED_8X16);
											OLED_ShowNum(64,33,0,2,OLED_8X16);
											OLED_ShowNum(88,33,0,2,OLED_8X16);
											OLED_Update();
										}
										
										break;
									case 1:
										if(work_timer_preset_index == 0||work_timer_preset_index==1||work_timer_preset_index == 2||work_timer_preset_index==3)
										{
											
											work_timer_remaining[0] = 0;
											work_timer_remaining[1] = 59;
											work_timer_remaining[2] = 59;
											
										}
										break;
									case 2:
										lighting_level++;
										if(lighting_level>4)
										{
											lighting_level = 0;
										}
										if(lighting_level==0)
										{
											LED2(0);
										}
										else if(lighting_level ==4)
										{
											LED2(1);
										}
										break;
									case 3:
										auxiliary_lighting_state  =!auxiliary_lighting_state;
										if(auxiliary_lighting_state == 0)
										{
											LED3(0);
										}
										else
										{
											LED3(1);
										}
										
										break;
									case 4:
										OLED_Clear();
										Delay_ms(1);
										work_timer_preset_page_active = 0;
										break;
								}
								
							}
							while(work_timer_custom_page_active ==1)
							{
								Modbus_Poll();
								Sensor_Cache_Update();
								OLED_Clear();
								Key_Num = Get_Key();
								switch(Key_Num)
								{
									case 0:
										DS1302_Read_GetTime();
									
										OLED_ShowString(24,1,"-  -",OLED_6X8);
										OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
										OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
										OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
										OLED_ShowString(90,1,":  :",OLED_6X8);
										OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
										OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
										OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
										OLED_ShowString(1,56,"OK",OLED_6X8);
										OLED_ShowString(116,56,"BK",OLED_6X8);
										
										OLED_ShowString(28,17,"CUSTOM TIMER",OLED_6X8);
										OLED_ShowString(48,33,":  :  ",OLED_8X16);
										OLED_ShowNum(32,33,custom_timer_remaining[0],2,OLED_8X16);
										OLED_ShowNum(56,33,custom_timer_remaining[1],2,OLED_8X16);
										OLED_ShowNum(80,33,custom_timer_remaining[2],2,OLED_8X16);
										OLED_DrawLine(custom_timer_cursor_x[custom_timer_edit_index],49,custom_timer_cursor_x[custom_timer_edit_index]+16,49);
										
										if(custom_timer_remaining[2]>59)
										{
											custom_timer_remaining[2] = 0;
											custom_timer_remaining[1]++;
										}
										if(custom_timer_remaining[1]>59)
										{
											custom_timer_remaining[1] = 0;
											custom_timer_remaining[0]++;
										}
										OLED_Update();
										while(work_timer_running_page_active ==1)
										{
											Modbus_Poll();
											Sensor_Cache_Update();
											OLED_Clear();
											Key_Num = Get_Key();
											switch(Key_Num)
											{
												case 0:
													DS1302_Read_GetTime();
												
													OLED_ShowString(24,1,"-  -",OLED_6X8);
													OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
													OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
													OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
													OLED_ShowString(90,1,":  :",OLED_6X8);
													OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
													OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
													OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
													OLED_ShowString(1,56,"OK",OLED_6X8);
													OLED_ShowString(116,56,"BK",OLED_6X8);
																	
													OLED_ShowString(33,17,"TIME LEFT",OLED_6X8);
													OLED_ShowString(48,33,":  :",OLED_8X16);
													OLED_ShowNum(32,33,custom_timer_remaining[0],2,OLED_8X16);
													OLED_ShowNum(56,33,custom_timer_remaining[1],2,OLED_8X16);
													OLED_ShowNum(80,33,custom_timer_remaining[2],2,OLED_8X16);
													OLED_Update();
													if(custom_timer_remaining[0] == 0&&custom_timer_remaining[1]==4&&custom_timer_remaining[2]==59)
													{
														if(warning_repeat_counter ==0)
														{
														SendArray(voice_frame_timer_warning,9);
														}
														warning_repeat_counter++;
														if(warning_repeat_counter>20)
														{
															warning_repeat_counter = 0;
														}
													}
														if(proximity_distance_cm <10)
														{
															if(warning_repeat_counter ==0)
															{
															SendArray(voice_frame_proximity_warning,9);
															}
															warning_repeat_counter++;
															if(warning_repeat_counter>20)
															{
																warning_repeat_counter = 0;
															}
														}
														if(ambient_lux>3000)
														{
															if(warning_repeat_counter==0)
															{
															SendArray(voice_frame_high_illuminance,9);
															}
															warning_repeat_counter++;
															if(warning_repeat_counter>20)
															{
																warning_repeat_counter =0;
															}
														}
														if(ambient_lux<300)
														{
															if(warning_repeat_counter==0)
															{
															SendArray(voice_frame_low_illuminance,9);
															}
															warning_repeat_counter++;
															if(warning_repeat_counter>20)
															{
																warning_repeat_counter =0;
															}
														}
													
													break;
												case 1:
														custom_timer_remaining[0] = 0;
														custom_timer_remaining[1] = 59;
														custom_timer_remaining[2] = 59;
													
													break;
												case 2:
													lighting_level++;
													if(lighting_level>4)
													{
														lighting_level = 0;
													}
													if(lighting_level==0)
													{
														LED2(0);
													}
													else if(lighting_level ==4)
													{
														LED2(1);
													}
													break;
												case 3:
													auxiliary_lighting_state  =!auxiliary_lighting_state;
													if(auxiliary_lighting_state == 0)
													{
														LED3(0);
													}
													else
													{
														LED3(1);
													}
													break;
												case 4:
													work_timer_running_page_active = 0;
													custom_timer_running = 0;
													break;
												
											}
										}
										break;
									case 1:
										work_timer_running_page_active = 1;
										custom_timer_running = 1;
										break;
									case 2:
										if(custom_timer_edit_index==0)
										{
											custom_timer_remaining[0]++;
											
										}
										else if(custom_timer_edit_index==1)
										{
											custom_timer_remaining[1]++;
										}
										else if(custom_timer_edit_index==2)
										{
											custom_timer_remaining[2]++;
										}
										break;
									case 3:
										work_timer_custom_page_active = 0;
										break;
									case 4:
										
										custom_timer_edit_index++;
										if(custom_timer_edit_index>2)
										{
											custom_timer_edit_index = 0;
										}
										
										break;
								}
							
							}
							
							OLED_Update();
							break;
						
						case 1:
							work_timer_preset_page_active =1;
							break;
						
						case 2:
							OLED_Clear();
							Delay_ms(1);
							work_timer_preset_index++;
							if(work_timer_preset_index>3)
							{
								work_timer_preset_index = 0;
							}
							break;
						
						case 3:
							work_timer_custom_page_active =1;
							break;
						
						case 4:
							ui_page_active = 0;
							break;
					}
						
				}
				
				while((ui_page_active == 1 && i ==1)||usart2_buf[1]==0x12)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					switch(Key_Num)
					{
						case 0:
							DS1302_Read_GetTime();
							OLED_ShowString(24,1,"-  -",OLED_6X8);
							OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
							OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
							OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
							OLED_ShowString(90,1,":  :",OLED_6X8);
							OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
							OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
							OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
							
							
							OLED_ShowString(1,56,"OK",OLED_6X8);
							OLED_ShowString(116,56,"BK",OLED_6X8);
							
							OLED_ShowString(25,17,"20  -  -  ",OLED_8X16);
							OLED_ShowNum(41,17,rtc_date_bcd[0],2,OLED_8X16);
							OLED_ShowNum(65,17,rtc_date_bcd[1],2,OLED_8X16);
							OLED_ShowNum(89,17,rtc_date_bcd[2],2,OLED_8X16);
							OLED_ShowString(40,41,"-  -  ",OLED_8X16);
							OLED_ShowNum(25,35,rtc_time_bcd[0],2,OLED_8X16);
							OLED_ShowNum(49,35,rtc_time_bcd[1],2,OLED_8X16);
							OLED_ShowNum(73,35,rtc_time_bcd[2],2,OLED_8X16);
							if((rtc_edit_field_index>0&&rtc_edit_field_index<3)||rtc_edit_field_index==0)
							{
								OLED_DrawLine(rtc_edit_cursor_x[rtc_edit_field_index],rtc_edit_cursor_y[0],rtc_edit_cursor_x[rtc_edit_field_index]+16,rtc_edit_cursor_y[0]);
							}
							else
							{
								OLED_DrawLine(rtc_edit_cursor_x[rtc_edit_field_index],rtc_edit_cursor_y[1],rtc_edit_cursor_x[rtc_edit_field_index]+16,rtc_edit_cursor_y[1]);
							}
							OLED_Update();
							break;
						
						case 1:
							DS1302_Data_Set(decimal_digits_to_bcd(rtc_time_bcd[2]),
											decimal_digits_to_bcd(rtc_time_bcd[1]),
											decimal_digits_to_bcd(rtc_time_bcd[0]),
											decimal_digits_to_bcd(rtc_date_bcd[1]),
											decimal_digits_to_bcd(rtc_date_bcd[2]),
											decimal_digits_to_bcd(rtc_date_bcd[0]));
							ui_page_active = 0;
							break;
						
						case 2:
							if(rtc_edit_field_index == 0)
							{
								rtc_date_bcd[0]++;
								if(rtc_date_bcd[0]>99)
								{
									rtc_date_bcd[0] = 0;
								}
							}
							else if(rtc_edit_field_index == 1)
							{
								rtc_date_bcd[1]++;
								if(rtc_date_bcd[1]>12)
								{
									rtc_date_bcd[1] = 0;
								}
							}
							else if(rtc_edit_field_index == 2)
							{
								rtc_date_bcd[2]++;
								if(rtc_date_bcd[2]>32)
								{
									rtc_date_bcd[2] = 0;
								}
							}
							else if(rtc_edit_field_index == 3)
							{
								rtc_time_bcd[0]++;
								if(rtc_time_bcd[0]>23)
								{
									rtc_time_bcd[0] = 0;
								}
							}
							else if(rtc_edit_field_index == 4)
							{
								rtc_time_bcd[1]++;
								if(rtc_time_bcd[1]>59)
								{
									rtc_time_bcd[1] = 0;
								}
							}
							else if(rtc_edit_field_index == 5)
							{
								rtc_time_bcd[2]++;
								if(rtc_time_bcd[2]>59)
								{
									rtc_time_bcd[2] = 0;
								}
							}
							
							
							break;
						
						case 3:
							if(rtc_edit_field_index == 0)
							{
								rtc_date_bcd[0]--;
								if(rtc_date_bcd[0]<0)
								{
									rtc_date_bcd[0] = 99;
								}
							}
							else if(rtc_edit_field_index == 1)
							{
								rtc_date_bcd[1]--;
								if(rtc_date_bcd[1]<0)
								{
									rtc_date_bcd[1] = 12;
								}
							}
							else if(rtc_edit_field_index == 2)
							{
								rtc_date_bcd[2]--;
								if(rtc_date_bcd[2]<0)
								{
									rtc_date_bcd[2] = 30;
								}
							}
							else if(rtc_edit_field_index == 3)
							{
								rtc_time_bcd[0]--;
								if(rtc_time_bcd[0]<0)
								{
									rtc_time_bcd[0] = 23;
								}
							}
							else if(rtc_edit_field_index == 4)
							{
								rtc_time_bcd[1]--;
								if(rtc_time_bcd[1]<0)
								{
									rtc_time_bcd[1] = 59;
								}
							}
							else if(rtc_edit_field_index == 5)
							{
								rtc_time_bcd[2]--;
								if(rtc_time_bcd[2]<0)
								{
									rtc_time_bcd[2] = 59;
								}
							}
							break;
						
						case 4:
							rtc_edit_field_index++;
							if(rtc_edit_field_index>5)
							{
								rtc_edit_field_index = 0;
							}
								
							break;
					}
						
				}
/* 环境数据页面。 */
				while((ui_page_active == 1 && i ==2)||usart2_buf[1]==0x0B)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					OLED_ShowString(5,1,"LUX",OLED_8X16);
					OLED_ShowString(53,1,":    lx",OLED_8X16);
					OLED_ShowNum(61,1,ambient_lux,4,OLED_8X16);
					OLED_ShowString(5,17,"DIST",OLED_8X16);
					OLED_ShowString(53,17,":    cm",OLED_8X16);
					OLED_ShowNum(61,17,proximity_distance_cm,4,OLED_8X16);
					OLED_ShowString(5,33,"HUM",OLED_8X16);
					OLED_ShowString(53,33,":  . %",OLED_8X16);
					OLED_ShowNum(61,33,humidity_integer,2,OLED_8X16);
					OLED_ShowNum(85,33,humidity_decimal,1,OLED_8X16);
					OLED_ShowString(5,49,"TEMP",OLED_8X16);
					OLED_ShowString(53,49,":  . C",OLED_8X16);
					OLED_ShowNum(61,49,temperature_integer,2,OLED_8X16);
					OLED_ShowNum(85,49,temperature_decimal,1,OLED_8X16);
					
					OLED_ShowString(116,56,"BK",OLED_6X8);
					Key_Num = Get_Key();
					if(Key_Num == 0)
					{
						
					}
					
					else if(Key_Num == 4)
					{
						ui_page_active = 0;
						OLED_Clear();
						break;
					}
					OLED_Update();
				}
/* 照明设置页面。 */
				while(lighting_settings_page_active == 1)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					
					switch(Key_Num)
					{
						case 0:
						DS1302_Read_GetTime();
						OLED_ShowString(24,1,"-  -",OLED_6X8);
						OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
						OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
						OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
						OLED_ShowString(90,1,":  :",OLED_6X8);
						OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
						OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
						OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
						
						
						OLED_ShowString(40,17,"CH1:-",OLED_6X8);
						OLED_ShowString(40,26,"RGB IND:-",OLED_6X8);
						OLED_ShowString(40,35,"LEVEL:-",OLED_6X8);
						OLED_ShowString(40,43,"AUX:-",OLED_6X8);
						OLED_ShowString(1,56,"OK",OLED_6X8);
						OLED_DrawCircle(32,lighting_menu_cursor_y[j],2,OLED_FILLED);
						if(j == 0)
						{
							if(lighting_channel1_state == 1)
							{
								LED1(1);
								OLED_ShowString(76,17,"_ON",OLED_6X8);
							}
							else
							{
								LED1(0);
								OLED_ShowString(76,17,"_OFF",OLED_6X8);
							}
							
						}
						else if(j == 1)
						{
							if(rgb_indicator_mode == 0){RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);}
							else if(rgb_indicator_mode == 1){RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);}
							else if(rgb_indicator_mode == 2){RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);}
							else if(rgb_indicator_mode == 3){RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);}
							else if(rgb_indicator_mode == 4){RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);}
							else if(rgb_indicator_mode == 5){RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);}
							else if(rgb_indicator_mode == 6){RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);}
							else if(rgb_indicator_mode == 7){RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);}
							else if(rgb_indicator_mode == 8)
							{
								rgb_indicator_effect_state = 0;
								if(rgb_indicator_speed ==0)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000&&rgb_indicator_phase<=2000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000&&rgb_indicator_phase<=3000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000&&rgb_indicator_phase<=4000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000&&rgb_indicator_phase<=5000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>5000&&rgb_indicator_phase<=6000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000&&rgb_indicator_phase<=7000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000&&rgb_indicator_phase<=8000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000&&rgb_indicator_phase<=9000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000&&rgb_indicator_phase<=10000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000&&rgb_indicator_phase<=11000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>11000&&rgb_indicator_phase<=12000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000&&rgb_indicator_phase<=13000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000&&rgb_indicator_phase<=14000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>14000&&rgb_indicator_phase<=15000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>15000&&rgb_indicator_phase<=16000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>16000&&rgb_indicator_phase<=17000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>17000&&rgb_indicator_phase<=18000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									
								}
								if(rgb_indicator_speed ==1)			/*中速 */
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/2&&rgb_indicator_phase<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/2&&rgb_indicator_phase<=3000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000/2&&rgb_indicator_phase<=4000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/2&&rgb_indicator_phase<=5000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>5000/2&&rgb_indicator_phase<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000/2&&rgb_indicator_phase<=7000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000/2&&rgb_indicator_phase<=8000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000/2&&rgb_indicator_phase<=9000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000/2&&rgb_indicator_phase<=10000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000/2&&rgb_indicator_phase<=11000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>11000/2&&rgb_indicator_phase<=12000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000/2&&rgb_indicator_phase<=13000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000/2&&rgb_indicator_phase<=14000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>14000/2&&rgb_indicator_phase<=15000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>15000/2&&rgb_indicator_phase<=16000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>16000/2&&rgb_indicator_phase<=17000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>17000/2&&rgb_indicator_phase<=18000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(rgb_indicator_phase>9000)
									{
										rgb_indicator_phase = 0;
									}
								}
									if(rgb_indicator_speed ==2)			/*快速 */
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/4&&rgb_indicator_phase<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/4&&rgb_indicator_phase<=3000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000/4&&rgb_indicator_phase<=4000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/4&&rgb_indicator_phase<=5000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>5000/4&&rgb_indicator_phase<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000/4&&rgb_indicator_phase<=7000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000/4&&rgb_indicator_phase<=8000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000/4&&rgb_indicator_phase<=9000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000/4&&rgb_indicator_phase<=10000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000/4&&rgb_indicator_phase<=11000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>11000/4&&rgb_indicator_phase<=12000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000/4&&rgb_indicator_phase<=13000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000/4&&rgb_indicator_phase<=14000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>14000/4&&rgb_indicator_phase<=15000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>15000/4&&rgb_indicator_phase<=16000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>16000/4&&rgb_indicator_phase<=17000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>17000/4&&rgb_indicator_phase<=18000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(rgb_indicator_phase>4500)
									{
										rgb_indicator_phase = 0;
									}
								}
							}
							else if(rgb_indicator_mode == 9)
							{
								rgb_indicator_effect_state = 1;
								if(rgb_indicator_speed ==0)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000&&rgb_indicator_phase<=2000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000&&rgb_indicator_phase<=3000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000&&rgb_indicator_phase<=4000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000&&rgb_indicator_phase<=5000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000&&rgb_indicator_phase<=6000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000&&rgb_indicator_phase<=7000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000&&rgb_indicator_phase<=8000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000&&rgb_indicator_phase<=9000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000&&rgb_indicator_phase<=10000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000&&rgb_indicator_phase<=11000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>11000&&rgb_indicator_phase<=12000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000&&rgb_indicator_phase<=13000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000&&rgb_indicator_phase<=14000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
								}
								else if(rgb_indicator_speed == 1)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/2&&rgb_indicator_phase<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/2&&rgb_indicator_phase<=3000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000/2&&rgb_indicator_phase<=4000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/2&&rgb_indicator_phase<=5000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000/2&&rgb_indicator_phase<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000/2&&rgb_indicator_phase<=7000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000/2&&rgb_indicator_phase<=8000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000/2&&rgb_indicator_phase<=9000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000/2&&rgb_indicator_phase<=10000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000/2&&rgb_indicator_phase<=11000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>11000/2&&rgb_indicator_phase<=12000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000/2&&rgb_indicator_phase<=13000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000/2&&rgb_indicator_phase<=14000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(rgb_indicator_phase>7000)
									{
										rgb_indicator_phase =0;
									}
								}
								else if(rgb_indicator_speed == 2)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/4&&rgb_indicator_phase<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/4&&rgb_indicator_phase<=3000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>3000/4&&rgb_indicator_phase<=4000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/4&&rgb_indicator_phase<=5000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000/4&&rgb_indicator_phase<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>6000/4&&rgb_indicator_phase<=7000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>7000/4&&rgb_indicator_phase<=8000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>8000/4&&rgb_indicator_phase<=9000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>9000/4&&rgb_indicator_phase<=10000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>10000/4&&rgb_indicator_phase<=11000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>11000/4&&rgb_indicator_phase<=12000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>12000/4&&rgb_indicator_phase<=13000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>13000/4&&rgb_indicator_phase<=14000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(rgb_indicator_phase>3500)
									{
										rgb_indicator_phase =0;
									}
								}
							}
							else if(rgb_indicator_mode == 10)
							{
								rgb_indicator_effect_state = 2;
								if(rgb_indicator_speed ==0)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000&&rgb_indicator_phase<=2000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000&&rgb_indicator_phase<=3000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>3000&&rgb_indicator_phase<=4000)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000&&rgb_indicator_phase<=5000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000&&rgb_indicator_phase<=6000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>6000&&rgb_indicator_phase<=7000)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
								}
								else if(rgb_indicator_speed ==1)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/2&&rgb_indicator_phase<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/2&&rgb_indicator_phase<=3000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>3000/2&&rgb_indicator_phase<=4000/2)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/2&&rgb_indicator_phase<=5000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000/2&&rgb_indicator_phase<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>6000/2&&rgb_indicator_phase<=7000/2)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
									if(rgb_indicator_phase>4500)
									{
										rgb_indicator_phase = 0;
									}
									
								}
								else if(rgb_indicator_speed ==2)
								{
									if(rgb_indicator_phase>0&&rgb_indicator_phase<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>1000/4&&rgb_indicator_phase<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>2000/4&&rgb_indicator_phase<=3000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>3000/4&&rgb_indicator_phase<=4000/4)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(rgb_indicator_phase>4000/4&&rgb_indicator_phase<=5000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>5000/4&&rgb_indicator_phase<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(rgb_indicator_phase>6000/4&&rgb_indicator_phase<=7000/4)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
									if(rgb_indicator_phase>2250)
									{
										rgb_indicator_phase =0;
									}
								}
							}
							
							OLED_ShowNum(91,26,rgb_indicator_mode,2,OLED_6X8);
							OLED_ShowNum(108,26,rgb_indicator_speed,1,OLED_6X8);
						}
						else if(j == 2)
						{

							if(lighting_level == 0)
							{
								LED2(0);
							}
							else if(lighting_level == 4)
							{
								LED2(1);
							}
							else if(lighting_level == 3)
							{
								;
							}
							else if(lighting_level == 2)
							{
								;
							}
							else if(lighting_level == 1)
							{
								;
							}
							OLED_ShowNum(76,35,lighting_level,1,OLED_6X8);
							
						}
						else if(j == 3)
						{
							if(auxiliary_lighting_state == 1)
							{
								LED3(1);
								OLED_ShowString(76,43,"_ON",OLED_6X8);
							}
							else
							{
								LED3(0);
								OLED_ShowString(76,43,"_OFF",OLED_6X8);
							}
						}
						
						
						OLED_Update();
						 break;
						case 1:
							
							if(j == 2)
							{
								lighting_level++;
								if(lighting_level > 4)
								{
									lighting_level = 0;
								}
							}
							else if(j ==0)
							{
								lighting_channel1_state = !lighting_channel1_state;
							}
							else if(j ==3)
							{
								auxiliary_lighting_state = !auxiliary_lighting_state;
							}
							else if(j == 1)
							{
								rgb_indicator_mode++;
								if(rgb_indicator_mode >10)
								{
									rgb_indicator_mode = 0;
								}
							}
						 break;
						case 2:
							j++;
							if(j>3)
							{
								j = 0;
							}
						 break;
						case 3:
							OLED_Clear();
							Delay_ms(1);
							lighting_settings_page_active = 0;
						 break;
						case 4:
							rgb_indicator_speed++;
							if(rgb_indicator_speed>2)
							{
								rgb_indicator_speed = 0;
							}
						 break;
					
					}
				}
				
			break;
			case 1:
				OLED_Clear();
				Delay_ms(1);
				ui_page_active = 1;
			break;
			
			case 2:
				OLED_Clear();
				Delay_ms(1);
				i++;
				if(i>2)
				{
					 i= 0;
				}	
			break;
			
			case 3:
				OLED_Clear();
				Delay_ms(1);
				lighting_settings_page_active = 1;
			break;
			
			case 4:
				
			break;
		}
			
	}
		
}


