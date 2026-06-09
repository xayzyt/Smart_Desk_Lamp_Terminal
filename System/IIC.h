#ifndef __IIC_H
#define __IIC_H

void IIC_Start(void);
void IIC_Init(void);
void IIC_Stop(void);
void IIC_SendByte(uint8_t Byte);
uint8_t IIC_ReceiveByte(void);
void IIC_SendAck(uint8_t AckBit);
uint8_t IIC_ReceiveAck(void);



#define IIC_SCL(x)  GPIO_WriteBit(GPIOC,GPIO_Pin_15,(BitAction)(x))
#define IIC_SDA(x)  GPIO_WriteBit(GPIOC,GPIO_Pin_14,(BitAction)(x))
#define IIC_R       GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_14)



#endif
