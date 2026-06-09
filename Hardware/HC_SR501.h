#ifndef __HC_SR501_H
#define __HC_SR501_H

#define HC_SR501(x) GPIO_WriteBit(GPIOA, GPIO_Pin_4, (BitAction)(x))
void HC_SR501_Init(void);

#endif
