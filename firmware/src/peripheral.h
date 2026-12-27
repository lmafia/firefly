#ifndef PERIPHERAL_H
#define PERIPHERAL_H

#ifdef __cplusplus
extern "C" {
#endif

#define SBP_START_DEVICE_EVT    0x0001
#define SBP_LED_TICK_EVT        0x0002
#define SBP_BUTTON_EVT          0x0004
#define SBP_SELFTEST_EVT        0x0008
#define SBP_NOTIFY_EVT          0x0010
#define SBP_BATTERY_EVT         0x0020

void Peripheral_Init(void);
uint16_t Peripheral_ProcessEvent(uint8_t task_id, uint16_t events);

#ifdef __cplusplus
}
#endif

#endif
