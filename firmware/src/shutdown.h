#ifndef SHUTDOWN_H
#define SHUTDOWN_H

#include <stdint.h>

/* Stop BLE, LEDs and peripherals, then enter CH592 Shutdown.
 * Wake is SW1/PB15. The call does not return.
 */
void Power_EnterDeepShutdown(uint16_t connHandle);

#endif
