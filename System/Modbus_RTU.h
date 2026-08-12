#ifndef __MODBUS_RTU_H
#define __MODBUS_RTU_H

#include "stm32f10x.h"

/* 当前设备的 Modbus 从站地址。主站发送给其他地址的帧会被忽略。 */
#define MODBUS_SLAVE_ADDRESS       0x01

/* 接收缓冲区采用双缓冲，避免主循环解析时覆盖中断正在接收的数据。 */
#define MODBUS_RX_BUFFER_SIZE      128
#define MODBUS_TX_BUFFER_SIZE      32

/* 当前实现支持的功能码：读保持寄存器、读输入寄存器、写单个保持寄存器。 */
#define MODBUS_FUNCTION_READ_HOLDING   0x03
#define MODBUS_FUNCTION_READ_INPUT     0x04
#define MODBUS_FUNCTION_WRITE_SINGLE   0x06

void Modbus_RTU_Init(void);
void Modbus_Poll(void);
uint16_t Modbus_CRC16(const uint8_t *Data, uint16_t Length);

#endif
