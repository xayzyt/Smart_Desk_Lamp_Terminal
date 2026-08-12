#ifndef __TIME_H
#define __TIME_H

extern volatile uint32_t sensor_cache_tick;

void Timebase_TIM1_Init(uint16_t arr, uint16_t psc);

#endif



