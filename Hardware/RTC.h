#ifndef __RTC_H
#define __RTC_H

#define CE(x) GPIO_WriteBit(GPIOA, GPIO_Pin_12, (BitAction)(x))
#define CLK(x) GPIO_WriteBit(GPIOA, GPIO_Pin_8, (BitAction)(x))
#define Data(x) GPIO_WriteBit(GPIOA, GPIO_Pin_11, (BitAction)(x))

struct Time_Data
{
    uint16_t Year;
    uint8_t Month;
    uint8_t week;
    uint8_t Day;

    uint8_t Hour;
    uint8_t Min;
    uint8_t Sec;
    
};


void DS1302_Init(void);
void DS1302_IO_Out(void);
void DS1302_IO_IN(void);
void DS1302_Send_Byte_Command(uint8_t Dat);
uint8_t DS1302_Read_Byte(void);
void DS1302_WriteByte(uint8_t Address,uint8_t Data);
void DS1302_Data_Set(uint8_t Sec,uint8_t Min,uint8_t Hour,uint8_t Day,uint8_t Month,uint16_t Year);
void DS1302_Read_Data(void);
void DS1302_Read_GetTime(void);
#endif
