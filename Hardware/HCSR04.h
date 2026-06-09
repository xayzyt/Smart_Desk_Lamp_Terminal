#ifndef __HCSR04_H
#define __HCSR04_H

void HC_SR04_IO_Init(void);
void TIM4_ON(void);
void TIM4_OFF(void);
uint32_t Get_Count(void);
float Get_Distance(void);

#endif
