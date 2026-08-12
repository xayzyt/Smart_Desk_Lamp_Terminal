#ifndef __MAIN_H
#define __MAIN_H

/* 主程序共享数据和灯光控制接口。 */

/* 传感器数据：整数位和小数位分开保存，Modbus 返回时按 ×10 组合。 */
uint8_t Humi_Z,Humi_X,Tem_Z,Tem_X;     //温湿度

/* 语音模块播报指令，数组内容为固定协议帧。 */
/////////语音播报数组//////////
uint8_t Notice_Buf_00001[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x01,0x8D,0xEF};   //欢迎回来，我的主人
uint8_t Notice_Buf_00002[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x02,0x8E,0xEF};   //温馨提醒，你的学习时长还剩下5分钟哦
uint8_t Notice_Buf_00003[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x03,0x8F,0xEF};   //检测到您的坐姿不规范，请正确规范一下您的坐姿哦
uint8_t Notice_Buf_00004[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x04,0x90,0xEF};   //温馨提醒，周围环境太暗了哦，请调整好环境照明
uint8_t Notice_Buf_00005[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x05,0x91,0xEF};   //温馨提醒，周围环境太亮了哦，请调整好环境照明
uint8_t Notice_Buf_00006[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x06,0x92,0xEF};   //当前时间为中午12点了哦，注意午休
uint8_t Notice_Buf_00007[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x07,0x93,0xEF};   // 当前时间为晚上12点了哦，注意不要熬夜
uint8_t Notice_Buf_00008[9]={0x7E,0x09,0xFF,0xFF,07,0x00,0x08,0x94,0xEF};   // 您要去哪儿丫，还会回来吗？

extern volatile uint8_t usart2_buf[2];
extern struct Time_Data Time_Dat;

/* 提供给本地按键界面和 Modbus 控制层共用的灯光控制接口。
 * State：0 关闭，非 0 开启；Level：0~4；Mode：0~10；Speed：0~2。
 */
void Lamp_Set_LED1(uint8_t State);
void Lamp_Set_LED2_Level(uint8_t Level);
void Lamp_Set_LED3(uint8_t State);
void Lamp_Set_RGB_Mode(uint8_t Mode);
void Lamp_Set_RGB_Speed(uint8_t Speed);
#endif

