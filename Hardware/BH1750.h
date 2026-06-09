#ifndef __BH1750_H
#define __BH1750_H

#define BH1750_Address  0x46

void Single_Write_BH1750(uint8_t Address);
void Series_Write_BH1750(void);
float Get_BH1750(void);

#endif
