#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

/* CH592 WWDG is an 8-bit up-counter clocked at 131072/Fsys.
 * At 60 MHz the longest timeout is about 559 ms, so the main loop and a
 * 200 ms housekeeping task both reload the counter.
 */
void Watchdog_Start(void);
void Watchdog_Feed(void);
void Watchdog_Stop(void);
uint8_t Watchdog_IsActive(void);

#endif
