#include "stm32f10x.h"                  // Device header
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
/* OLED 菜单状态：坐标数组保存各级菜单光标的像素位置。 */
uint8_t Set_Main_GB[3] = {25,41,57};            //主界面光标位置
uint8_t return_page_GB[4] = {21,29,38,46};			//翻转界面光标
//extern uint8_t  GB_Radius ;

/* 灯光与页面状态由本地按键、USART2 语音命令和 Modbus 共用。 */
uint8_t Mode = 0;								//进入三大模式标志位
uint8_t return_led1 = 0;						//第一个台灯按键
volatile uint8_t return_led3 = 0;						//大灯按键
volatile uint8_t return_dangwei = 0;						//调节第二个台灯挡位的标志位
float lrght;                                      //最近一次有效光照缓存，单位 lx
float Distance;                                  //最近一次有效距离缓存，单位 cm
uint8_t return_page = 0; 						//进入翻转界面led灯的标志位
volatile uint8_t return_RGB = 0;							//三色灯的状态
extern volatile uint8_t rgb_led_state;
extern volatile uint16_t return_rgb_led_count;
volatile uint8_t rgb_led_speed = 0;
/* RTC 设置界面使用的日期、时间和光标状态。 */
int16_t Data_Buf[3] = {00,01,01};						//日期变量数组
int16_t Time_Buf[3] = {00,00,00};						//时间变量数组
uint8_t GB_count = 0;									//修改指定的数据的变量
uint8_t gb_x[6] = {41,65,89,25,49,73};
uint8_t gb_y[2] = {34,50};
/* 学习模式状态；volatile 变量会被 TIM1 中断和主循环共同访问。 */
volatile uint8_t stu_mode_gb = 0;										//学习模式之下的光标
uint8_t stu_page1 = 0;											//学习模式时间选择界面
uint8_t stu_page2 = 0;											//自定义学习时间的界面
volatile int16_t stu_time_buf[3] = {0,59,59};							//学习时间时分秒		
uint8_t stu_time_zdy_xg = 0;
volatile int16_t stu_time_zdy_buf[3] = {0,59,59};
uint8_t stu_time_zdy_gb[3] = {32,56,80};
uint8_t stu_page3 = 0;
volatile uint8_t stu_time_stop=0;
uint8_t stu_time_jg = 0;

/* 每次只采集一种传感器，三种传感器约每 1.2 秒各更新一次缓存。 */
#define SENSOR_CACHE_STEP_MS 400U

/* 将十进制整数先转成字符串，再按十六进制文本解析。 */
int hex_int_to_decimal(int hex_int) 
{
    char hex_str[20];
    sprintf(hex_str, "%d", hex_int);  // 转为字符串
    return (int)strtol(hex_str, NULL, 16);  // 十六进制转十进制
}

extern void time1_Init(uint16_t ARR,uint16_t PSC);

void Lamp_Set_LED1(uint8_t State)
{
	/* 台灯1只有开/关两种状态，统一由此函数更新状态变量和 GPIO。 */
	if (State != 0U)
	{
		return_led1 = 1U;
	}
	else
	{
		return_led1 = 0U;
	}
	LED1(return_led1);
}

void Lamp_Set_LED2_Level(uint8_t Level)
{
	/* 台灯2支持 0~4 档；当前硬件仅在 0 档和 4 档切换输出电平。 */
	if (Level > 4U)
	{
		Level = 4U;
	}
	return_dangwei = Level;
	if (Level == 0U)
	{
		LED2(0);
	}
	else if (Level == 4U)
	{
		LED2(1);
	}
}

void Lamp_Set_LED3(uint8_t State)
{
	/* 大灯开关控制，同时保留状态供 Modbus 读取。 */
	if (State != 0U)
	{
		return_led3 = 1U;
	}
	else
	{
		return_led3 = 0U;
	}
	LED3(return_led3);
}

void Lamp_Set_RGB_Mode(uint8_t ModeValue)
{
	/* 0~7 为固定颜色，8~10 为动态效果；超出范围时回到关闭模式。 */
	if (ModeValue > 10U)
	{
		ModeValue = 0U;
	}
	return_RGB = ModeValue;
	return_rgb_led_count = 0U;
	if (ModeValue >= 8U)
	{
		rgb_led_state = ModeValue - 8U;
	}
	else
	{
		rgb_led_state = 0U;
	}
	if (ModeValue < 8U)
	{
		RGB_LED_SetMode(ModeValue);
	}
	else
	{
		RGB_LED_EffectUpdate(ModeValue, rgb_led_speed, 0U);
	}
}

void Lamp_Set_RGB_Speed(uint8_t Speed)
{
	/* RGB 动态效果速度范围为 0~2，修改速度后从当前效果起点重新计时。 */
	if (Speed > 2U)
	{
		Speed = 2U;
	}
	rgb_led_speed = Speed;
	return_rgb_led_count = 0U;
}

static void Sensor_Cache_Update(void)
{
	static uint32_t LastUpdateTick = 0U;
	static uint8_t SensorStep = 0U;
	uint32_t CurrentTick = sensor_cache_tick;
	float MeasuredDistance;

	/* 无符号减法可以正确处理 32 位毫秒计数回绕。 */
	if ((uint32_t)(CurrentTick - LastUpdateTick) < SENSOR_CACHE_STEP_MS)
	{
		return;
	}
	LastUpdateTick = CurrentTick;

	/* 分散阻塞式采集，避免三个传感器在同一轮主循环连续占用 CPU。 */
	if (SensorStep == 0U)
	{
		lrght = Get_BH1750();
	}
	else if (SensorStep == 1U)
	{
		/* DHT11 校验失败时不会改写参数，因此会保留最近一次有效值。 */
		Get_DHT11_Data(&Humi_Z, &Humi_X, &Tem_Z, &Tem_X);
	}
	else
	{
		MeasuredDistance = Get_Distance();
		/* 超时返回负数时保留上一次有效缓存，供界面和 Modbus 继续读取。 */
		if (MeasuredDistance >= 0.0f)
		{
			Distance = MeasuredDistance;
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
	uint8_t i = 0;								//主界面光标位置变量
	uint8_t j = 0;								//灯界面光标位置变量
	/* 外设初始化顺序：传感器/显示、串口协议、时钟定时器和灯光输出。 */
	IIC_Init();
	HC_SR04_IO_Init();
	OLED_Init();
	USART2_Init(9600);
	Modbus_RTU_Init();
	DS1302_Init();
	time1_Init(1000-1,72-1);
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
				/* 远程命令：01/02 控制大灯，03/04/05 调节台灯2，06 关闭台灯2，09/0A 全开/全关。 */
				if(usart2_buf[1]==0x01){usart2_buf[1] =0x00;Lamp_Set_LED3(1);}
				else if(usart2_buf[1]==0x02){usart2_buf[1] =0x00;Lamp_Set_LED3(0);}
//				OLED_ShowHexNum(0,33,usart2_buf[1],2,OLED_8X16);
				else if(usart2_buf[1]==0x03){usart2_buf[1] =0x00;Lamp_Set_LED2_Level(1);}
				else if(usart2_buf[1]==0x04){usart2_buf[1] =0x00;if(return_dangwei>0U)Lamp_Set_LED2_Level(return_dangwei-1U);}
				else if(usart2_buf[1]==0x05){usart2_buf[1] =0x00;if(return_dangwei<3U)Lamp_Set_LED2_Level(return_dangwei+1U);}
				if(return_dangwei==0)
				{
					LED2(0);
				}
				else if(return_dangwei==4)
				{
					LED2(1);
				}
				else if(usart2_buf[1]==0x06){Lamp_Set_LED2_Level(0);usart2_buf[1] =0x00;}
				else if(usart2_buf[1]==0x09){Lamp_Set_LED2_Level(4);Lamp_Set_LED1(1);Lamp_Set_RGB_Mode(1);Lamp_Set_LED3(1);usart2_buf[1] =0x00;}//打开所有灯
				else if(usart2_buf[1]==0x0A){Lamp_Set_LED2_Level(0);Lamp_Set_LED1(0);Lamp_Set_RGB_Mode(0);Lamp_Set_LED3(0);usart2_buf[1] =0x00;}//关闭所有灯
				
				
//////////////////////////时间日期显示////////////////////////////////////////////
			    ///////////////日期显示/////////////
				OLED_ShowString(24,1,"-  -",OLED_6X8);
				OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
				OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
				OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
				///////////////时间显示/////////////
				OLED_ShowString(90,1,":  :",OLED_6X8);
				OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
				OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
				OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
				
			
			
//////////////////////////显示主界面选项////////////////////////////////////////////				
				OLED_ShowChinese(35,17,"\xD1\xA7\xCF\xB0\xC4\xA3\xCA\xBD");
				OLED_ShowChinese(35,33,"\xC9\xE8\xD6\xC3\xCA\xB1\xBC\xE4");
				OLED_ShowChinese(35,49,"\xCF\xD4\xCA\xBE\xCA\xFD\xBE\xDD");
				OLED_ShowString(1,56,"OK",OLED_6X8);
				OLED_ShowString(116,56,"BK",OLED_6X8);
				
				OLED_DrawCircle(28,Set_Main_GB[i],3,OLED_FILLED);
				OLED_Update();
//////////////////////////进入学习模式界面////////////////////////////////////////////				
				while(Mode == 1 && i ==0)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					switch(Key_Num)
					{
						case 0:
							
							DS1302_Read_GetTime();
							///////////////日期显示/////////////
							OLED_ShowString(24,1,"-  -",OLED_6X8);
							OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
							OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
							OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
							///////////////时间显示/////////////
							OLED_ShowString(90,1,":  :",OLED_6X8);
							OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
							OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
							OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
						
							
							///////////////OK和BK显示/////////////
							OLED_ShowString(1,56,"OK",OLED_6X8);
							OLED_ShowString(116,56,"BK",OLED_6X8);
							OLED_ShowChinese(40,17,"\xC9\xE8\xD6\xC3\xCA\xB1\xBC\xE4");


							if(stu_mode_gb == 0)
							{
								OLED_DrawCircle(35,41,2,OLED_FILLED);
								OLED_ShowString(40,33,"1",OLED_8X16);
								OLED_ShowString(40,49,"2",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(stu_mode_gb == 1)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"1",OLED_8X16);
								OLED_ShowString(40,49,"2",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(stu_mode_gb == 2)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"2",OLED_8X16);
								OLED_ShowString(40,49,"3",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							else if(stu_mode_gb == 3)
							{
								OLED_DrawCircle(35,57,2,OLED_FILLED);
								OLED_ShowString(40,33,"3",OLED_8X16);
								OLED_ShowString(40,49,"5",OLED_8X16);
								OLED_ShowChinese(48,33,"\xD0\xA1\xCA\xB1");
								OLED_ShowChinese(48,49,"\xD0\xA1\xCA\xB1");
							}
							while(stu_page1 == 1)
							{
								Modbus_Poll();
								Sensor_Cache_Update();
								OLED_Clear();
								Key_Num = Get_Key();
								switch(Key_Num)
								{
									case 0:
										DS1302_Read_GetTime();
										///////////////日期显示/////////////
									
										OLED_ShowString(24,1,"-  -",OLED_6X8);
										OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
										OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
										OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
										///////////////时间显示/////////////
										OLED_ShowString(90,1,":  :",OLED_6X8);
										OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
										OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
										OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
											///////////////OK和BK显示/////////////
										OLED_ShowString(1,56,"OK",OLED_6X8);
										OLED_ShowString(116,56,"BK",OLED_6X8);
										
										
										if(stu_mode_gb == 0)
										{
											OLED_Clear();
											OLED_ShowChinese(40,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,stu_time_buf[0],2,OLED_8X16);
											OLED_ShowNum(64,33,stu_time_buf[1],2,OLED_8X16);
											OLED_ShowNum(88,33,stu_time_buf[2],2,OLED_8X16);
											OLED_Update();
											if(stu_time_buf[0] == 0&&stu_time_buf[1]==4&&stu_time_buf[2]==59)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00002,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(Distance <10)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00003,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(lrght>3000)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00005,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											if(lrght<300)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00004,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											
										}
										else if(stu_mode_gb == 1)
										{
											OLED_Clear();
											OLED_ShowChinese(40,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,stu_time_buf[0]+1,2,OLED_8X16);
											OLED_ShowNum(64,33,stu_time_buf[1],2,OLED_8X16);
											OLED_ShowNum(88,33,stu_time_buf[2],2,OLED_8X16);
											OLED_Update();
											if(stu_time_buf[0] == 0&&stu_time_buf[1]==4&&stu_time_buf[2]==59)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00002,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(Distance <10)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00003,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(lrght>3000)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00005,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											if(lrght<300)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00004,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
										}
										else if(stu_mode_gb == 2)
										{
											OLED_Clear();
											OLED_ShowChinese(40,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,stu_time_buf[0]+2,2,OLED_8X16);
											OLED_ShowNum(64,33,stu_time_buf[1],2,OLED_8X16);
											OLED_ShowNum(88,33,stu_time_buf[2],2,OLED_8X16);
											OLED_Update();
											if(stu_time_buf[0] == 0&&stu_time_buf[1]==4&&stu_time_buf[2]==59)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00002,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(Distance <10)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00003,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(lrght>3000)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00005,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											if(lrght<300)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00004,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											
										}
										else if(stu_mode_gb == 3)
										{
											OLED_Clear();
											OLED_ShowChinese(40,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,stu_time_buf[0]+4,2,OLED_8X16);
											OLED_ShowNum(64,33,stu_time_buf[1],2,OLED_8X16);
											OLED_ShowNum(88,33,stu_time_buf[2],2,OLED_8X16);
											OLED_Update();
											if(stu_time_buf[0] == 0&&stu_time_buf[1]==4&&stu_time_buf[2]==59)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00002,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(Distance <10)
											{
												if(stu_time_jg ==0)
												{
												SendArray(Notice_Buf_00003,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg = 0;
												}
											}
											if(lrght>3000)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00005,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
											if(lrght<300)
											{
												if(stu_time_jg==0)
												{
												SendArray(Notice_Buf_00004,9);
												}
												stu_time_jg++;
												if(stu_time_jg>20)
												{
													stu_time_jg =0;
												}
											}
										}
										else if(stu_mode_gb == 4)
										{
											OLED_Clear();
											OLED_ShowChinese(40,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
											OLED_ShowString(56,33,":  :",OLED_8X16);
											OLED_ShowNum(40,33,0,2,OLED_8X16);
											OLED_ShowNum(64,33,0,2,OLED_8X16);
											OLED_ShowNum(88,33,0,2,OLED_8X16);
											OLED_Update();
										}
										
										break;
									case 1:
										if(stu_mode_gb == 0||stu_mode_gb==1||stu_mode_gb == 2||stu_mode_gb==3)
										{
											
											stu_time_buf[0] = 0;
											stu_time_buf[1] = 59;
											stu_time_buf[2] = 59;
											
										}
										break;
									case 2:
										return_dangwei++;
										if(return_dangwei>4)
										{
											return_dangwei = 0;
										}
										if(return_dangwei==0)
										{
											LED2(0);
										}
										else if(return_dangwei ==4)
										{
											LED2(1);
										}
										break;
									case 3:
										return_led3  =!return_led3;
										if(return_led3 == 0)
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
										stu_page1 = 0;
										break;
								}
								
							}
							while(stu_page2 ==1)
							{
								Modbus_Poll();
								Sensor_Cache_Update();
								OLED_Clear();
								Key_Num = Get_Key();
								switch(Key_Num)
								{
									case 0:
										DS1302_Read_GetTime();
										///////////////日期显示/////////////
									
										OLED_ShowString(24,1,"-  -",OLED_6X8);
										OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
										OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
										OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
										///////////////时间显示/////////////
										OLED_ShowString(90,1,":  :",OLED_6X8);
										OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
										OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
										OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
											///////////////OK和BK显示/////////////
										OLED_ShowString(1,56,"OK",OLED_6X8);
										OLED_ShowString(116,56,"BK",OLED_6X8);
										
										OLED_ShowChinese(25,17,"\xD7\xD4\xB6\xA8\xD2\xE5\xCA\xB1\xBC\xE4");
										OLED_ShowString(48,33,":  :  ",OLED_8X16);
										OLED_ShowNum(32,33,stu_time_zdy_buf[0],2,OLED_8X16);
										OLED_ShowNum(56,33,stu_time_zdy_buf[1],2,OLED_8X16);
										OLED_ShowNum(80,33,stu_time_zdy_buf[2],2,OLED_8X16);
										OLED_DrawLine(stu_time_zdy_gb[stu_time_zdy_xg],49,stu_time_zdy_gb[stu_time_zdy_xg]+16,49);
										
										if(stu_time_zdy_buf[2]>59)
										{
											stu_time_zdy_buf[2] = 0;
											stu_time_zdy_buf[1]++;
										}
										if(stu_time_zdy_buf[1]>59)
										{
											stu_time_zdy_buf[1] = 0;
											stu_time_zdy_buf[0]++;
										}
										OLED_Update();
										while(stu_page3 ==1)
										{
											Modbus_Poll();
											Sensor_Cache_Update();
											OLED_Clear();
											Key_Num = Get_Key();
											switch(Key_Num)
											{
												case 0:
													DS1302_Read_GetTime();
													///////////////日期显示/////////////
												
													OLED_ShowString(24,1,"-  -",OLED_6X8);
													OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
													OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
													OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
													///////////////时间显示/////////////
													OLED_ShowString(90,1,":  :",OLED_6X8);
													OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
													OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
													OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
														///////////////OK和BK显示/////////////
													OLED_ShowString(1,56,"OK",OLED_6X8);
													OLED_ShowString(116,56,"BK",OLED_6X8);
																	
													OLED_ShowChinese(33,17,"\xCA\xA3\xD3\xE0\xCA\xB1\xBC\xE4");
													OLED_ShowString(48,33,":  :",OLED_8X16);
													OLED_ShowNum(32,33,stu_time_zdy_buf[0],2,OLED_8X16);
													OLED_ShowNum(56,33,stu_time_zdy_buf[1],2,OLED_8X16);
													OLED_ShowNum(80,33,stu_time_zdy_buf[2],2,OLED_8X16);
													OLED_Update();
													if(stu_time_zdy_buf[0] == 0&&stu_time_zdy_buf[1]==4&&stu_time_zdy_buf[2]==59)
													{
														if(stu_time_jg ==0)
														{
														SendArray(Notice_Buf_00002,9);
														}
														stu_time_jg++;
														if(stu_time_jg>20)
														{
															stu_time_jg = 0;
														}
													}
														if(Distance <10)
														{
															if(stu_time_jg ==0)
															{
															SendArray(Notice_Buf_00003,9);
															}
															stu_time_jg++;
															if(stu_time_jg>20)
															{
																stu_time_jg = 0;
															}
														}
														if(lrght>3000)
														{
															if(stu_time_jg==0)
															{
															SendArray(Notice_Buf_00005,9);
															}
															stu_time_jg++;
															if(stu_time_jg>20)
															{
																stu_time_jg =0;
															}
														}
														if(lrght<300)
														{
															if(stu_time_jg==0)
															{
															SendArray(Notice_Buf_00004,9);
															}
															stu_time_jg++;
															if(stu_time_jg>20)
															{
																stu_time_jg =0;
															}
														}
													
													break;
												case 1:
														stu_time_zdy_buf[0] = 0;
														stu_time_zdy_buf[1] = 59;
														stu_time_zdy_buf[2] = 59;
													
													break;
												case 2:
													return_dangwei++;
													if(return_dangwei>4)
													{
														return_dangwei = 0;
													}
													if(return_dangwei==0)
													{
														LED2(0);
													}
													else if(return_dangwei ==4)
													{
														LED2(1);
													}
													break;
												case 3:
													return_led3  =!return_led3;
													if(return_led3 == 0)
													{
														LED3(0);
													}
													else
													{
														LED3(1);
													}
													break;
												case 4:
													stu_page3 = 0;
													stu_time_stop = 0;
													break;
												
											}
										}
										break;
									case 1:
										stu_page3 = 1;
										stu_time_stop = 1;
										break;
									case 2:
										if(stu_time_zdy_xg==0)
										{
											stu_time_zdy_buf[0]++;
											
										}
										else if(stu_time_zdy_xg==1)
										{
											stu_time_zdy_buf[1]++;
										}
										else if(stu_time_zdy_xg==2)
										{
											stu_time_zdy_buf[2]++;
										}
										break;
									case 3:
										stu_page2 = 0;
										break;
									case 4:
										
										stu_time_zdy_xg++;
										if(stu_time_zdy_xg>2)
										{
											stu_time_zdy_xg = 0;
										}
										
										break;
								}
							
							}
							
							OLED_Update();
							break;
						
						case 1:
							stu_page1 =1;
							break;
						
						case 2:
							OLED_Clear();
							Delay_ms(1);
							stu_mode_gb++;
							if(stu_mode_gb>3)
							{
								stu_mode_gb = 0;
							}
							break;
						
						case 3:
							stu_page2 =1;
							break;
						
						case 4:
							Mode = 0;
							break;
					}
						
				}
				
//////////////////////////进入设置时间界面////////////////////////////////////////////				
				while((Mode == 1 && i ==1)||usart2_buf[1]==0x12)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					switch(Key_Num)
					{
						case 0:
							DS1302_Read_GetTime();
							///////////////日期显示/////////////
							OLED_ShowString(24,1,"-  -",OLED_6X8);
							OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
							OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
							OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
							///////////////时间显示/////////////
							OLED_ShowString(90,1,":  :",OLED_6X8);
							OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
							OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
							OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
							
							
							///////////////OK和BK显示/////////////
							OLED_ShowString(1,56,"OK",OLED_6X8);
							OLED_ShowString(116,56,"BK",OLED_6X8);
							
							OLED_ShowString(25,17,"20  -  -  ",OLED_8X16);
							OLED_ShowNum(41,17,Data_Buf[0],2,OLED_8X16);
							OLED_ShowNum(65,17,Data_Buf[1],2,OLED_8X16);
							OLED_ShowNum(89,17,Data_Buf[2],2,OLED_8X16);
							OLED_ShowString(40,41,"-  -  ",OLED_8X16);
							OLED_ShowNum(25,35,Time_Buf[0],2,OLED_8X16);
							OLED_ShowNum(49,35,Time_Buf[1],2,OLED_8X16);
							OLED_ShowNum(73,35,Time_Buf[2],2,OLED_8X16);
							if((GB_count>0&&GB_count<3)||GB_count==0)
							{
								OLED_DrawLine(gb_x[GB_count],gb_y[0],gb_x[GB_count]+16,gb_y[0]);
							}
							else
							{
								OLED_DrawLine(gb_x[GB_count],gb_y[1],gb_x[GB_count]+16,gb_y[1]);
							}
							OLED_Update();
							break;
						
						case 1:
							DS1302_Data_Set(hex_int_to_decimal(Time_Buf[2]),
											hex_int_to_decimal(Time_Buf[1]),
											hex_int_to_decimal(Time_Buf[0]),
											hex_int_to_decimal(Data_Buf[1]),
											hex_int_to_decimal(Data_Buf[2]),
											hex_int_to_decimal(Data_Buf[0]));
							Mode = 0;
							break;
						
						case 2:
							if(GB_count == 0)
							{
								Data_Buf[0]++;
								if(Data_Buf[0]>99)
								{
									Data_Buf[0] = 0;
								}
							}
							else if(GB_count == 1)
							{
								Data_Buf[1]++;
								if(Data_Buf[1]>12)
								{
									Data_Buf[1] = 0;
								}
							}
							else if(GB_count == 2)
							{
								Data_Buf[2]++;
								if(Data_Buf[2]>32)
								{
									Data_Buf[2] = 0;
								}
							}
							else if(GB_count == 3)
							{
								Time_Buf[0]++;
								if(Time_Buf[0]>23)
								{
									Time_Buf[0] = 0;
								}
							}
							else if(GB_count == 4)
							{
								Time_Buf[1]++;
								if(Time_Buf[1]>59)
								{
									Time_Buf[1] = 0;
								}
							}
							else if(GB_count == 5)
							{
								Time_Buf[2]++;
								if(Time_Buf[2]>59)
								{
									Time_Buf[2] = 0;
								}
							}
							
							
							break;
						
						case 3:
							if(GB_count == 0)
							{
								Data_Buf[0]--;
								if(Data_Buf[0]<0)
								{
									Data_Buf[0] = 99;
								}
							}
							else if(GB_count == 1)
							{
								Data_Buf[1]--;
								if(Data_Buf[1]<0)
								{
									Data_Buf[1] = 12;
								}
							}
							else if(GB_count == 2)
							{
								Data_Buf[2]--;
								if(Data_Buf[2]<0)
								{
									Data_Buf[2] = 30;
								}
							}
							else if(GB_count == 3)
							{
								Time_Buf[0]--;
								if(Time_Buf[0]<0)
								{
									Time_Buf[0] = 23;
								}
							}
							else if(GB_count == 4)
							{
								Time_Buf[1]--;
								if(Time_Buf[1]<0)
								{
									Time_Buf[1] = 59;
								}
							}
							else if(GB_count == 5)
							{
								Time_Buf[2]--;
								if(Time_Buf[2]<0)
								{
									Time_Buf[2] = 59;
								}
							}
							break;
						
						case 4:
							GB_count++;
							if(GB_count>5)
							{
								GB_count = 0;
							}
								
							break;
					}
						
				}
//////////////////////////进入显示数据界面////////////////////////////////////////////				
				while((Mode == 1 && i ==2)||usart2_buf[1]==0x0B)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					OLED_ShowChinese(5,1,"\xB9\xE2\xD5\xD5\xB6\xC8");
					OLED_ShowString(53,1,":    lx",OLED_8X16);
					OLED_ShowNum(61,1,lrght,4,OLED_8X16);
					OLED_ShowChinese(5,17,"\xBE\xE0\xC0\xEB");
					OLED_ShowString(53,17,":    cm",OLED_8X16);
					OLED_ShowNum(61,17,Distance,4,OLED_8X16);
					OLED_ShowChinese(5,33,"\xCA\xAA\xB6\xC8");
					OLED_ShowString(53,33,":  . %",OLED_8X16);
					OLED_ShowNum(61,33,Humi_Z,2,OLED_8X16);
					OLED_ShowNum(85,33,Humi_X,1,OLED_8X16);
					OLED_ShowChinese(5,49,"\xCE\xC2\xB6\xC8");   
					OLED_ShowString(53,49,":  . C",OLED_8X16);
					OLED_ShowNum(61,49,Tem_Z,2,OLED_8X16);
					OLED_ShowNum(85,49,Tem_X,1,OLED_8X16);
					///////////////OK和BK显示/////////////
					
					OLED_ShowString(116,56,"BK",OLED_6X8);
					Key_Num = Get_Key();
					if(Key_Num == 0)
					{
						
					}
					
					else if(Key_Num == 4)
					{
						Mode = 0;
						OLED_Clear();
						break;
					}
					OLED_Update();
				}
//////////////////////////进入翻转界面////////////////////////////////////////////
				while(return_page == 1)
				{
					Modbus_Poll();
					Sensor_Cache_Update();
					OLED_Clear();
					Key_Num = Get_Key();
					
					switch(Key_Num)
					{
						case 0:
						DS1302_Read_GetTime();
//////////////////////////时间日期显示////////////////////////////////////////////
						///////////////日期显示/////////////
						OLED_ShowString(24,1,"-  -",OLED_6X8);
						OLED_ShowNum(0,1,Time_Dat.Year,4,OLED_6X8);
						OLED_ShowNum(30,1,Time_Dat.Month,2,OLED_6X8);
						OLED_ShowNum(48,1,Time_Dat.Day,2,OLED_6X8);
						///////////////时间显示/////////////
						OLED_ShowString(90,1,":  :",OLED_6X8);
						OLED_ShowNum(78,1,Time_Dat.Hour,2,OLED_6X8);
						OLED_ShowNum(96,1,Time_Dat.Min,2,OLED_6X8);
						OLED_ShowNum(114,1,Time_Dat.Sec,2,OLED_6X8);
						
						
						OLED_ShowString(40,17,"LED_1:-",OLED_6X8);
						OLED_ShowString(40,26,"LED_RGB:-",OLED_6X8);
						OLED_ShowString(40,35,"LED_2:-",OLED_6X8);
						OLED_ShowString(40,43,"LED_3:-",OLED_6X8);
						OLED_ShowString(1,56,"OK",OLED_6X8);
						OLED_DrawCircle(32,return_page_GB[j],2,OLED_FILLED);
						if(j == 0)
						{
							if(return_led1 == 1)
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
							if(return_RGB == 0){RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);}
							else if(return_RGB == 1){RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);}
							else if(return_RGB == 2){RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);}
							else if(return_RGB == 3){RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);}
							else if(return_RGB == 4){RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);}
							else if(return_RGB == 5){RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);}
							else if(return_RGB == 6){RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);}
							else if(return_RGB == 7){RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);}
							else if(return_RGB == 8)
							{
								rgb_led_state = 0;
								if(rgb_led_speed ==0)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000&&return_rgb_led_count<=2000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000&&return_rgb_led_count<=3000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000&&return_rgb_led_count<=4000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000&&return_rgb_led_count<=5000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>5000&&return_rgb_led_count<=6000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000&&return_rgb_led_count<=7000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000&&return_rgb_led_count<=8000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000&&return_rgb_led_count<=9000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000&&return_rgb_led_count<=10000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000&&return_rgb_led_count<=11000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>11000&&return_rgb_led_count<=12000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000&&return_rgb_led_count<=13000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000&&return_rgb_led_count<=14000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>14000&&return_rgb_led_count<=15000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>15000&&return_rgb_led_count<=16000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>16000&&return_rgb_led_count<=17000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>17000&&return_rgb_led_count<=18000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									
								}
								if(rgb_led_speed ==1)			//中速
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/2&&return_rgb_led_count<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/2&&return_rgb_led_count<=3000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000/2&&return_rgb_led_count<=4000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/2&&return_rgb_led_count<=5000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>5000/2&&return_rgb_led_count<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000/2&&return_rgb_led_count<=7000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000/2&&return_rgb_led_count<=8000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000/2&&return_rgb_led_count<=9000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000/2&&return_rgb_led_count<=10000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000/2&&return_rgb_led_count<=11000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>11000/2&&return_rgb_led_count<=12000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000/2&&return_rgb_led_count<=13000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000/2&&return_rgb_led_count<=14000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>14000/2&&return_rgb_led_count<=15000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>15000/2&&return_rgb_led_count<=16000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>16000/2&&return_rgb_led_count<=17000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>17000/2&&return_rgb_led_count<=18000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(return_rgb_led_count>9000)
									{
										return_rgb_led_count = 0;
									}
								}
									if(rgb_led_speed ==2)			//快速
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/4&&return_rgb_led_count<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/4&&return_rgb_led_count<=3000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000/4&&return_rgb_led_count<=4000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/4&&return_rgb_led_count<=5000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>5000/4&&return_rgb_led_count<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000/4&&return_rgb_led_count<=7000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000/4&&return_rgb_led_count<=8000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000/4&&return_rgb_led_count<=9000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000/4&&return_rgb_led_count<=10000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000/4&&return_rgb_led_count<=11000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>11000/4&&return_rgb_led_count<=12000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000/4&&return_rgb_led_count<=13000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000/4&&return_rgb_led_count<=14000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>14000/4&&return_rgb_led_count<=15000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>15000/4&&return_rgb_led_count<=16000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>16000/4&&return_rgb_led_count<=17000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>17000/4&&return_rgb_led_count<=18000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(return_rgb_led_count>4500)
									{
										return_rgb_led_count = 0;
									}
								}
							}
							else if(return_RGB == 9)
							{
								rgb_led_state = 1;
								if(rgb_led_speed ==0)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000&&return_rgb_led_count<=2000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000&&return_rgb_led_count<=3000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000&&return_rgb_led_count<=4000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000&&return_rgb_led_count<=5000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000&&return_rgb_led_count<=6000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000&&return_rgb_led_count<=7000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000&&return_rgb_led_count<=8000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000&&return_rgb_led_count<=9000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000&&return_rgb_led_count<=10000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000&&return_rgb_led_count<=11000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>11000&&return_rgb_led_count<=12000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000&&return_rgb_led_count<=13000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000&&return_rgb_led_count<=14000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
								}
								else if(rgb_led_speed == 1)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/2&&return_rgb_led_count<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/2&&return_rgb_led_count<=3000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000/2&&return_rgb_led_count<=4000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/2&&return_rgb_led_count<=5000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000/2&&return_rgb_led_count<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000/2&&return_rgb_led_count<=7000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000/2&&return_rgb_led_count<=8000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000/2&&return_rgb_led_count<=9000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000/2&&return_rgb_led_count<=10000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000/2&&return_rgb_led_count<=11000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>11000/2&&return_rgb_led_count<=12000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000/2&&return_rgb_led_count<=13000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000/2&&return_rgb_led_count<=14000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(return_rgb_led_count>7000)
									{
										return_rgb_led_count =0;
									}
								}
								else if(rgb_led_speed == 2)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/4&&return_rgb_led_count<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/4&&return_rgb_led_count<=3000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>3000/4&&return_rgb_led_count<=4000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/4&&return_rgb_led_count<=5000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000/4&&return_rgb_led_count<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>6000/4&&return_rgb_led_count<=7000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>7000/4&&return_rgb_led_count<=8000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>8000/4&&return_rgb_led_count<=9000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>9000/4&&return_rgb_led_count<=10000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>10000/4&&return_rgb_led_count<=11000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>11000/4&&return_rgb_led_count<=12000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>12000/4&&return_rgb_led_count<=13000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>13000/4&&return_rgb_led_count<=14000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(0);
									}
									if(return_rgb_led_count>3500)
									{
										return_rgb_led_count =0;
									}
								}
							}
							else if(return_RGB == 10)
							{
								rgb_led_state = 2;
								if(rgb_led_speed ==0)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000&&return_rgb_led_count<=2000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000&&return_rgb_led_count<=3000)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>3000&&return_rgb_led_count<=4000)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000&&return_rgb_led_count<=5000)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000&&return_rgb_led_count<=6000)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>6000&&return_rgb_led_count<=7000)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
								}
								else if(rgb_led_speed ==1)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/2&&return_rgb_led_count<=2000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/2&&return_rgb_led_count<=3000/2)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>3000/2&&return_rgb_led_count<=4000/2)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/2&&return_rgb_led_count<=5000/2)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000/2&&return_rgb_led_count<=6000/2)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>6000/2&&return_rgb_led_count<=7000/2)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
									if(return_rgb_led_count>4500)
									{
										return_rgb_led_count = 0;
									}
									
								}
								else if(rgb_led_speed ==2)
								{
									if(return_rgb_led_count>0&&return_rgb_led_count<=1000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(0);
									}
									else if(return_rgb_led_count>1000/4&&return_rgb_led_count<=2000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>2000/4&&return_rgb_led_count<=3000/4)
									{
										RGB_LED1(0);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>3000/4&&return_rgb_led_count<=4000/4)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(0);
									}
									else if(return_rgb_led_count>4000/4&&return_rgb_led_count<=5000/4)
									{
										RGB_LED1(100);RGB_LED2(0);RGB_LED3(100);
									}
									else if(return_rgb_led_count>5000/4&&return_rgb_led_count<=6000/4)
									{
										RGB_LED1(0);RGB_LED2(100);RGB_LED3(100);
									}
									else if(return_rgb_led_count>6000/4&&return_rgb_led_count<=7000/4)
									{
										RGB_LED1(100);RGB_LED2(100);RGB_LED3(100);
									}
									if(return_rgb_led_count>2250)
									{
										return_rgb_led_count =0;
									}
								}
							}
							
							OLED_ShowNum(91,26,return_RGB,2,OLED_6X8);
							OLED_ShowNum(108,26,rgb_led_speed,1,OLED_6X8);
						}
						else if(j == 2)
						{

							if(return_dangwei == 0)
							{
								LED2(0);
							}
							else if(return_dangwei == 4)
							{
								LED2(1);
							}
							else if(return_dangwei == 3)
							{
								;
							}
							else if(return_dangwei == 2)
							{
								;
							}
							else if(return_dangwei == 1)
							{
								;
							}
							OLED_ShowNum(76,35,return_dangwei,1,OLED_6X8);
							
						}
						else if(j == 3)
						{
							if(return_led3 == 1)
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
								return_dangwei++;
								if(return_dangwei > 4)
								{
									return_dangwei = 0;
								}
							}
							else if(j ==0)
							{
								return_led1 = !return_led1;
							}
							else if(j ==3)
							{
								return_led3 = !return_led3;
							}
							else if(j == 1)
							{
								return_RGB++;
								if(return_RGB >10)
								{
									return_RGB = 0;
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
							return_page = 0;
						 break;
						case 4:
							rgb_led_speed++;
							if(rgb_led_speed>2)
							{
								rgb_led_speed = 0;
							}
						 break;
					
					}
				}
				
			break;
			case 1:
				//确认我们所选择的功能菜单
				OLED_Clear();
				Delay_ms(1);
				Mode = 1;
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
				return_page = 1;
			break;
			
			case 4:
				
			break;
		}
			
	}
		
}


