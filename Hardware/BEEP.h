#ifndef __BEEP_H
#define __BEEP_H

#define BEEP(x) GPIO_WriteBit(GPIOB, GPIO_Pin_5, (BitAction)(x))

void BEEP_Init(void);

#endif


