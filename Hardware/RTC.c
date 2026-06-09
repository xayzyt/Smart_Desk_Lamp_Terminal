#include "stm32f10x.h"                  // Device header
#include "RTC.h"
#include "Delay.h"
void DS1302_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA,ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12;//CE
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
    GPIO_ResetBits(GPIOA,GPIO_Pin_12);
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8;//CLK
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
    GPIO_ResetBits(GPIOA,GPIO_Pin_8);


}

void DS1302_IO_Out(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA,ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;//数据传输引脚
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
    GPIO_ResetBits(GPIOA,GPIO_Pin_11);
}

void DS1302_IO_IN(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA,ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;//数据传输引脚
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;//浮空输入
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
  
}


void DS1302_Send_Byte_Command(uint8_t Dat)
{
     uint8_t i;	   
	   CLK(0);
	   DS1302_IO_Out();
	   for(i=0;i<8;i++)
	  {
		   CLK(0);
			 if(Dat&0x01)
			 {
			   Data(1);			 
			 }
			 else 
			 {
			   Data(0);
			 }
			 CLK(1);
			 Dat>>=1;
			 
		}
}


//完整读取一个字节信号
uint8_t DS1302_ReadByte(uint8_t Command)
{
    uint8_t i,Dat=0x00;
	  CE(0);
	  CLK(0);
	  Delay_us(1);
	  CE(1);	  
	  Delay_us(1);
	  DS1302_Send_Byte_Command(Command);
	  DS1302_IO_IN();
	  for(i=0;i<8;i++)
    {
		   Delay_us(1);
			 Dat>>=1;
			 CLK(1);
			 Delay_us(1);
			 CLK(0);
			 Delay_us(15);
			 if(GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_11))
			 {
			    Dat|=0x80;
			 }		
		}  
	 Delay_us(1);
	 CE(0);
	 Data(0);
	 return Dat;
}



void DS1302_WriteByte(uint8_t Address,uint8_t Data)
{
    CE(0);
    CLK(0);
    Delay_us(1);
    CE(1);
    Delay_us(1);
    DS1302_Send_Byte_Command(Address);
    DS1302_Send_Byte_Command(Data);
    CE(0);
    Data(0);
	Delay_us(1);
}


void DS1302_Data_Set(uint8_t Sec,uint8_t Min,uint8_t Hour,uint8_t Day,uint8_t Month,uint16_t Year)
{
    DS1302_WriteByte(0x8E,0x00); //禁止写保护
    DS1302_WriteByte(0x80,Sec);
    DS1302_WriteByte(0x82,Min);
    DS1302_WriteByte(0x84,Hour);
    DS1302_WriteByte(0x86,Day);
    DS1302_WriteByte(0x88,Month);
   // DS1302_WriteByte(0x8A,Week);
    DS1302_WriteByte(0x8C,Year);
    DS1302_WriteByte(0x8E,0x80); //开启写保护

}

//读取写入的内容
uint16_t Read_Buf[7];
void DS1302_Read_Data(void)
{
    Read_Buf[0] = DS1302_ReadByte(0x81); //秒
    Read_Buf[1] = DS1302_ReadByte(0x83); //分
    Read_Buf[2] = DS1302_ReadByte(0x85); //时
    Read_Buf[3] = DS1302_ReadByte(0x87); //日
    Read_Buf[4] = DS1302_ReadByte(0x89); //月
   Read_Buf[5] = DS1302_ReadByte(0x8B); //周
    Read_Buf[6] = DS1302_ReadByte(0x8D); //年

}

struct Time_Data Time_Dat;
//将BCD格式转换为十进制格式
void DS1302_Read_GetTime(void)
{
    DS1302_Read_Data();
    Time_Dat.Sec = ((Read_Buf[0]>>4)*10)+(Read_Buf[0]&0x0F);
    Time_Dat.Min = ((Read_Buf[1]>>4)*10)+(Read_Buf[1]&0x0F);
    Time_Dat.Hour = ((Read_Buf[2]>>4)*10)+(Read_Buf[2]&0x0F);
    Time_Dat.Day = ((Read_Buf[3]>>4)*10)+(Read_Buf[3]&0x0F);
    Time_Dat.Month = ((Read_Buf[4]>>4)*10)+(Read_Buf[4]&0x0F);
   Time_Dat.week = Read_Buf[5];
    Time_Dat.Year = ((Read_Buf[6]>>4)*10)+(Read_Buf[6]&0x0F)+2000;
    
}

