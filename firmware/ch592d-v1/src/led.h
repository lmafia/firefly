#ifndef LED_H
#define LED_H

#include <stdint.h>

void Led_Init(void);
void Led_SetDuty(uint8_t r, uint8_t g, uint8_t b);
void Led_AllOff(void);
void Led_StopPwm(void);
void Led_ResumePwm(void);
uint8_t Led_PwmRunning(void);

#endif
