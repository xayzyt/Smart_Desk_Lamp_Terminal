#ifndef __DHT11_H
#define __DHT11_H

#define DHT11_CLK_GPIO RCC_APB2Periph_GPIOA
#define DHT11_PIN      GPIO_Pin_5
#define DHT11_GPIO     GPIOA

#define DHT11_Data(x) GPIO_WriteBit(DHT11_GPIO,DHT11_PIN,(BitAction)(x))
#define DHT11_R_Data  GPIO_ReadInputDataBit(DHT11_GPIO,DHT11_PIN)


void DHT11_IO_OUT(void);
void DHT11_IO_IN(void);
uint16_t DHT11_Ack(void);
uint8_t DHT11_Read_Bit(void);
uint8_t DHT11_Read_Byte(void);
void Get_DHT11_Data(uint8_t *humidity_integer,uint8_t *humidity_decimal,uint8_t *temperature_integer,uint8_t *temperature_decimal);
#endif
