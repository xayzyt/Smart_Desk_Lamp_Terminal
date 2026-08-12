#ifndef __LED_H
#define __LED_H

#define LED1(x) GPIO_WriteBit(GPIOA,GPIO_Pin_0,(BitAction)(x))
#define LED2(x) GPIO_WriteBit(GPIOA,GPIO_Pin_1,(BitAction)(x))
#define LED3(x) GPIO_WriteBit(GPIOB,GPIO_Pin_1,(BitAction)(x))  

void LED_USB_Init(void);

void RGB_LED_Init(void);


void RGB_LED1(uint8_t Light);

void RGB_LED2(uint8_t Light);

void RGB_LED3(uint8_t Light);

void RGB_LED_SetMode(uint8_t Mode);
void RGB_LED_EffectUpdate(uint8_t Mode, uint8_t Speed, uint16_t Phase);



#endif



