#include "stm32f10x.h"                  // STM32F10x系列微控制器头文件
#include "IIC.h"                        // I2C通信协议驱动头文件
#include "BH1750.h"                     // BH1750光照传感器头文件
#include "Delay.h"                      // 延时函数头文件

/**
  * @brief  向BH1750发送单字节命令
  * @param  Address: BH1750命令字节
  * @note   用于发送测量模式设置、复位等单字节命令
  */
void Single_Write_BH1750(uint8_t Address)
{
    IIC_Start();                       // 启动I2C通信
    IIC_SendByte(BH1750_Address);      // 发送BH1750设备地址（写模式）
    IIC_ReceiveAck();                  // 等待从机应答
    IIC_SendByte(Address);             // 发送命令字节（测量模式等）
    IIC_ReceiveAck();                  // 等待从机应答
    IIC_Stop();                        // 停止I2C通信
}

uint8_t BH1750_Buff[3];                // BH1750数据接收缓冲区（实际使用前2字节）

/**
  * @brief  从BH1750连续读取数据
  * @note   读取3个字节数据，前2字节为光照数据，第3字节通常不用
  */
void Series_Write_BH1750(void)
{
    uint8_t i;
    IIC_Start();                       // 启动I2C通信
    IIC_SendByte(BH1750_Address + 1);  // 发送BH1750设备地址（读模式：地址+1）
    IIC_ReceiveAck();                  // 等待从机应答
    
    // 连续读取3个字节数据
    for(i = 0; i < 3; i++)
    {
        BH1750_Buff[i] = IIC_ReceiveByte();  // 接收一个字节数据
        
        // 判断是否最后一个字节
        if(i == 2)
        {
            IIC_SendAck(1);             // 最后一个字节发送非应答信号(NACK)
        }
        else
        {
            IIC_SendAck(0);             // 非最后一个字节发送应答信号(ACK)
        }
    }
    IIC_Stop();                        // 停止I2C通信
    Delay_ms(5);                       // 延时5ms，确保操作完成
}

/**
  * @brief  获取BH1750光照强度值
  * @retval 光照强度值（单位：lx）
  * @note   执行完整测量流程：上电->设置测量模式->等待测量->读取数据->计算光照强度
  */
float Get_BH1750(void)
{
    uint16_t Data;                     // 原始数据存储变量
    float BH1750_Data;                 // 计算后的光照强度值
    
    Single_Write_BH1750(0x01);         // 发送上电命令（Power On）
    Single_Write_BH1750(0x10);         // 发送连续高分辨率测量模式命令（1lx分辨率，120ms测量时间）
    
    Delay_ms(120);                     // 等待测量完成（高分辨率模式需要120ms）
    
    Series_Write_BH1750();             // 读取测量数据
    
    // 将两个字节数据组合成16位整数（高字节在前）
    Data = (BH1750_Buff[0] << 8) + BH1750_Buff[1];
    
    // 将原始数据转换为光照强度（lx），公式：光照强度 = 原始值 / 1.2
    BH1750_Data = Data / 1.2f;
    
    return BH1750_Data;                // 返回光照强度值
}
