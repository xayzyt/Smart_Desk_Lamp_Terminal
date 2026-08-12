#include "Modbus_RTU.h"
#include "RS485.h"
#include "LED.h"

#define MODBUS_TIM                  TIM2
#define MODBUS_TIM_CLK              RCC_APB1Periph_TIM2
#define MODBUS_TIM_IRQn             TIM2_IRQn
#define MODBUS_TIM_IRQHandler       TIM2_IRQHandler
/* 9600 bps、8N1 时，3.5 个字符时间约为 3.65 ms，用于判断一帧结束。 */
#define MODBUS_FRAME_GAP_US         3650

extern float ambient_lux;
extern float proximity_distance_cm;
extern uint8_t humidity_integer;
extern uint8_t humidity_decimal;
extern uint8_t temperature_integer;
extern uint8_t temperature_decimal;

extern uint8_t lighting_channel1_state;
extern volatile uint8_t auxiliary_lighting_state;
extern volatile uint8_t lighting_level;
extern volatile uint8_t rgb_indicator_mode;
extern volatile uint8_t rgb_indicator_speed;
extern volatile uint8_t work_timer_preset_index;
extern volatile uint16_t rgb_indicator_phase;

extern void Lighting_Set_Channel1(uint8_t state);
extern void Lighting_Set_Auxiliary(uint8_t state);
extern void Lighting_Set_Level(uint8_t level);
extern void Indicator_Set_RGBMode(uint8_t mode);
extern void Indicator_Set_RGBSpeed(uint8_t speed);

/* 接收中断写入当前缓冲区，主循环解析已经封存的另一块缓冲区。 */
static uint8_t Modbus_RxBuffer[2][MODBUS_RX_BUFFER_SIZE];
static volatile uint8_t Modbus_RxActive = 0;       /*中断当前写入的缓冲区编号 */
static volatile uint16_t Modbus_RxLength = 0;      /*当前接收帧长度 */
static volatile uint8_t Modbus_RxOverflow = 0;     /*接收长度超过缓冲区标志 */
static volatile uint8_t Modbus_FramePending = 0;   /*存在待主循环处理的完整帧 */
static volatile uint8_t Modbus_FrameIndex = 0;     /*待处理帧所在缓冲区编号 */
static volatile uint16_t Modbus_FrameLength = 0;   /*待处理帧长度 */
static uint8_t Modbus_TxBuffer[MODBUS_TX_BUFFER_SIZE];

/* 使用 TIM2 检测 Modbus RTU 帧间隔，而不是依赖固定长度接收。 */
static void Modbus_TIM2_Init(void)
{
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	RCC_APB1PeriphClockCmd(MODBUS_TIM_CLK, ENABLE);

	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseStructure.TIM_Period = MODBUS_FRAME_GAP_US - 1;
	TIM_TimeBaseStructure.TIM_Prescaler = 72 - 1;
	TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(MODBUS_TIM, &TIM_TimeBaseStructure);
	TIM_ClearITPendingBit(MODBUS_TIM, TIM_IT_Update);
	TIM_ITConfig(MODBUS_TIM, TIM_IT_Update, ENABLE);
	TIM_Cmd(MODBUS_TIM, DISABLE);

	NVIC_InitStructure.NVIC_IRQChannel = MODBUS_TIM_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
}

static void Modbus_AddByte(uint8_t Byte)
{
	if (Modbus_RxLength < MODBUS_RX_BUFFER_SIZE)
	{
		Modbus_RxBuffer[Modbus_RxActive][Modbus_RxLength++] = Byte;
	}
	else
	{
		Modbus_RxOverflow = 1;
	}
}

/* 输入寄存器映射（只读缓存，不在请求处理中阻塞采集）：
 * 0x0000 光照度，0x0001 温度×10，0x0002 湿度×10，
 * 0x0003 距离，0x0004 作业计时预设索引。
 */
static uint16_t Modbus_ReadInputRegister(uint16_t Address)
{
	uint32_t Value;

	switch (Address)
	{
		case 0x0000:        /* 光照度，单位 lx */
			Value = (uint32_t)(ambient_lux + 0.5f);
			break;
		case 0x0001:        /* 温度，保留一位小数 */
			Value = (uint32_t)temperature_integer * 10U + temperature_decimal;
			break;
		case 0x0002:        /* 湿度，保留一位小数 */
			Value = (uint32_t)humidity_integer * 10U + humidity_decimal;
			break;
		case 0x0003:        /* 超声波距离，单位 cm */
			Value = (uint32_t)(proximity_distance_cm + 0.5f);
			break;
		case 0x0004:        /* 作业计时预设索引 */
			Value = work_timer_preset_index;
			break;
		default:
			Value = 0;
			break;
	}

	if (Value > 0xFFFFU)
	{
		Value = 0xFFFFU;
	}
	return (uint16_t)Value;
}

static uint16_t Modbus_ReadHoldingRegister(uint16_t Address)
{
	switch (Address)
	{
		case 0x0100: return lighting_channel1_state;       /* 照明通道1：0 关，1 开 */
		case 0x0101: return lighting_level;    /* 照明档位：0~4 */
		case 0x0102: return rgb_indicator_mode;        /* RGB模式：0~10 */
		case 0x0103: return auxiliary_lighting_state;       /* 辅助照明：0 关，1 开 */
		case 0x0104: return rgb_indicator_speed;     /* RGB速度：0~2 */
		default: return 0;
	}
}

static uint8_t Modbus_IsInputRangeValid(uint16_t Address, uint16_t Quantity)
{
	/* 同时限制起始地址、数量和结束地址，防止访问越过映射边界。 */
	return (Address <= 0x0004U &&
			Quantity > 0U && Quantity <= 5U &&
			(Address + Quantity) <= 0x0005U);
}

static uint8_t Modbus_IsHoldingRangeValid(uint16_t Address, uint16_t Quantity)
{
	return (Address >= 0x0100U && Address <= 0x0104U &&
			Quantity > 0U && Quantity <= 5U &&
			(Address + Quantity) <= 0x0105U);
}

static uint8_t Modbus_WriteHoldingRegister(uint16_t Address, uint16_t Value)
{
	/* 写入前校验每个控制量的合法范围，失败时由调用者返回异常码 0x03。 */
	switch (Address)
	{
		case 0x0100:
			if (Value > 1U) return 0;
			Lighting_Set_Channel1((uint8_t)Value);
			return 1;
		case 0x0101:
			if (Value > 4U) return 0;
			Lighting_Set_Level((uint8_t)Value);
			return 1;
		case 0x0102:
			if (Value > 10U) return 0;
			Indicator_Set_RGBMode((uint8_t)Value);
			return 1;
		case 0x0103:
			if (Value > 1U) return 0;
			Lighting_Set_Auxiliary((uint8_t)Value);
			return 1;
		case 0x0104:
			if (Value > 2U) return 0;
			Indicator_Set_RGBSpeed((uint8_t)Value);
			return 1;
		default:
			return 0;
	}
}

/* 发送 Modbus 异常响应：功能码 | 0x80、异常码、CRC。 */
static void Modbus_SendException(uint8_t Function, uint8_t Exception)
{
	uint16_t Crc;

	Modbus_TxBuffer[0] = MODBUS_SLAVE_ADDRESS;
	Modbus_TxBuffer[1] = Function | 0x80U;
	Modbus_TxBuffer[2] = Exception;
	Crc = Modbus_CRC16(Modbus_TxBuffer, 3);
	Modbus_TxBuffer[3] = (uint8_t)(Crc & 0xFFU);
	Modbus_TxBuffer[4] = (uint8_t)(Crc >> 8);
	RS485_Send(Modbus_TxBuffer, 5);
}

static void Modbus_HandleFrame(const uint8_t *Frame, uint16_t Length)
{
	uint8_t Function;
	uint16_t Address;
	uint16_t Quantity;
	uint16_t Value;
	uint16_t Crc;
	uint16_t i;

	/* 最短的标准请求帧为 8 字节：地址、功能码、地址、数量/数据、CRC。 */
	if (Length < 8U || Length > MODBUS_RX_BUFFER_SIZE)
	{
		return;
	}
	if (Frame[0] != MODBUS_SLAVE_ADDRESS)
	{
		return;
	}
	/* CRC 低字节在前，高字节在后。校验失败的帧不执行任何控制。 */
	Crc = Modbus_CRC16(Frame, Length - 2U);
	if (Frame[Length - 2U] != (uint8_t)(Crc & 0xFFU) ||
		Frame[Length - 1U] != (uint8_t)(Crc >> 8))
	{
		return;
	}

	/* CRC 和从站地址通过后，才允许读取或改变设备状态。 */
	Function = Frame[1];
	Address = ((uint16_t)Frame[2] << 8) | Frame[3];

	/* 读寄存器请求：按请求数量读取并以大端序组织返回数据。 */
	if (Function == MODBUS_FUNCTION_READ_HOLDING || Function == MODBUS_FUNCTION_READ_INPUT)
	{
		if (Length != 8U)
		{
			Modbus_SendException(Function, 0x03);
			return;
		}
		Quantity = ((uint16_t)Frame[4] << 8) | Frame[5];
		if (Function == MODBUS_FUNCTION_READ_HOLDING)
		{
			if (!Modbus_IsHoldingRangeValid(Address, Quantity))
			{
				if (Quantity == 0U || Quantity > 5U)
				{
					Modbus_SendException(Function, 0x03);
				}
				else
				{
					Modbus_SendException(Function, 0x02);
				}
				return;
			}
		}
		else if (!Modbus_IsInputRangeValid(Address, Quantity))
		{
			if (Quantity == 0U || Quantity > 5U)
			{
				Modbus_SendException(Function, 0x03);
			}
			else
			{
				Modbus_SendException(Function, 0x02);
			}
			return;
		}

		Modbus_TxBuffer[0] = MODBUS_SLAVE_ADDRESS;
		Modbus_TxBuffer[1] = Function;
		Modbus_TxBuffer[2] = (uint8_t)(Quantity * 2U);
		for (i = 0; i < Quantity; i++)
		{
			if (Function == MODBUS_FUNCTION_READ_HOLDING)
			{
				Value = Modbus_ReadHoldingRegister(Address + i);
			}
			else
			{
				Value = Modbus_ReadInputRegister(Address + i);
			}
			Modbus_TxBuffer[3U + i * 2U] = (uint8_t)(Value >> 8);
			Modbus_TxBuffer[4U + i * 2U] = (uint8_t)(Value & 0xFFU);
		}
		Crc = Modbus_CRC16(Modbus_TxBuffer, 3U + Quantity * 2U);
		Modbus_TxBuffer[3U + Quantity * 2U] = (uint8_t)(Crc & 0xFFU);
		Modbus_TxBuffer[4U + Quantity * 2U] = (uint8_t)(Crc >> 8);
		RS485_Send(Modbus_TxBuffer, 5U + Quantity * 2U);
		return;
	}

	/* 写单个保持寄存器成功后，按 Modbus 规范原样回显请求帧。 */
	if (Function == MODBUS_FUNCTION_WRITE_SINGLE)
	{
		if (Length != 8U)
		{
			Modbus_SendException(Function, 0x03);
			return;
		}
		Value = ((uint16_t)Frame[4] << 8) | Frame[5];
		if (!Modbus_IsHoldingRangeValid(Address, 1U))
		{
			Modbus_SendException(Function, 0x02);
			return;
		}
		if (!Modbus_WriteHoldingRegister(Address, Value))
		{
			Modbus_SendException(Function, 0x03);
			return;
		}
		for (i = 0; i < 8U; i++)
		{
			Modbus_TxBuffer[i] = Frame[i];
		}
		RS485_Send(Modbus_TxBuffer, 8);
		return;
	}

	/* 当前未实现的功能码返回 Illegal Function。 */
	Modbus_SendException(Function, 0x01);
}

uint16_t Modbus_CRC16(const uint8_t *Data, uint16_t Length)
{
	/* Modbus RTU 使用 CRC-16/A001，多项式为 0xA001，发送低字节在前。 */
	uint16_t Crc = 0xFFFFU;
	uint16_t i;
	uint8_t j;

	for (i = 0; i < Length; i++)
	{
		Crc ^= Data[i];
		for (j = 0; j < 8U; j++)
		{
			if (Crc & 0x0001U)
			{
				Crc = (Crc >> 1) ^ 0xA001U;
			}
			else
			{
				Crc >>= 1;
			}
		}
	}
	return Crc;
}

void Modbus_RTU_Init(void)
{
	NVIC_InitTypeDef NVIC_InitStructure;

	/* 先初始化收发器和帧间隔定时器，再打开串口接收中断。 */
	RS485_Init(9600);
	Modbus_TIM2_Init();

	NVIC_InitStructure.NVIC_IRQChannel = RS485_USART_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
	USART_ITConfig(RS485_USART, USART_IT_RXNE, ENABLE);
}

void Modbus_Poll(void)
{
	uint8_t FrameIndex;
	uint16_t FrameLength;

	/* 中断只负责收帧，协议解析放在主循环中，缩短中断执行时间。 */
	if (Modbus_FramePending == 0U)
	{
		return;
	}

	FrameIndex = Modbus_FrameIndex;
	FrameLength = Modbus_FrameLength;
	Modbus_FramePending = 0;
	Modbus_HandleFrame(Modbus_RxBuffer[FrameIndex], FrameLength);
}

void RS485_USART_IRQHandler(void)
{
	uint8_t Byte;

	/* 每收到一个字节就重启帧间隔定时器；定时器超时表示一帧结束。 */
	if (USART_GetITStatus(RS485_USART, USART_IT_RXNE) != RESET)
	{
		Byte = (uint8_t)USART_ReceiveData(RS485_USART);
		Modbus_AddByte(Byte);
		TIM_SetCounter(MODBUS_TIM, 0);
		TIM_ClearITPendingBit(MODBUS_TIM, TIM_IT_Update);
		TIM_Cmd(MODBUS_TIM, ENABLE);
	}
}

void MODBUS_TIM_IRQHandler(void)
{
	if (TIM_GetITStatus(MODBUS_TIM, TIM_IT_Update) != RESET)
	{
		/* 封存完整帧并切换接收缓冲区，等待 Modbus_Poll() 处理。 */
		TIM_ClearITPendingBit(MODBUS_TIM, TIM_IT_Update);
		TIM_Cmd(MODBUS_TIM, DISABLE);

		if (Modbus_RxLength >= 8U && Modbus_RxOverflow == 0U && Modbus_FramePending == 0U)
		{
			Modbus_FrameIndex = Modbus_RxActive;
			Modbus_FrameLength = Modbus_RxLength;
			Modbus_FramePending = 1;
			Modbus_RxActive ^= 1U;
		}
		Modbus_RxLength = 0;
		Modbus_RxOverflow = 0;
	}
}
