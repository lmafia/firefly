#ifndef BOARD_H
#define BOARD_H

#include "CH59x_common.h"

/* rgb11mm_ble_ch592d v2
 * Common-anode RGB, active LOW. Physical R/B are swapped vs silkscreen notes:
 *   RED   -> PB14 (pin 7, 120 ohm)
 *   GREEN -> PB13 (pin 8, 120 ohm)
 *   BLUE  -> PB12 (pin 9, 220 ohm)
 * Button SW1 -> PB15 (pin 6), active LOW, internal pull-up.
 */
#define PIN_LED_R          GPIO_Pin_14
#define PIN_LED_G          GPIO_Pin_13
#define PIN_LED_B          GPIO_Pin_12
#define PIN_LED_ALL        (PIN_LED_R | PIN_LED_G | PIN_LED_B)
#define PIN_BUTTON         GPIO_Pin_15

#define RGB_PKT_LEN_LEGACY 5
#define RGB_PKT_LEN        8
#define RGB_BREATH_PERIOD_MIN  5
#define RGB_BREATH_PERIOD_MAX  100
#define RGB_BREATH_PERIOD_DEF  28
#define RGB_BREATH_START_DEF   10
#define RGB_BREATH_END_DEF     255
#define FIREFLY_GLOW_R         190
#define FIREFLY_GLOW_G         255
#define FIREFLY_GLOW_B         28
#define FIREFLY_GLOW_PERIOD_DS 36
#define FIREFLY_GLOW_START     4
#define FIREFLY_GLOW_END       255
#define FIREFLY_GLOW_BRIGHT    200
#define RGB_MODE_OFF       0
#define RGB_MODE_SOLID     1
#define RGB_MODE_BREATH    2
#define RGB_MODE_RAINBOW   3
#define RGB_MODE_STROBE    4
#define RGB_MODE_MAX       4

#define BLE_LOCAL_NAME     "Firefly"

#define FW_VERSION_MAJOR   1
#define FW_VERSION_MINOR   2
#define FW_VERSION_PATCH   2
#define STATUS_PKT_LEN     16
#define STATUS_PROTO_VER   1
#define STATUS_FLAG_LOWBAT_WARN  0x40
#define SYS_CMD_LEN        3
#define SYS_CMD_MAGIC0     0x46
#define SYS_CMD_MAGIC1     0x46
#define SYS_CMD_SHUTDOWN   0x01
#define SYS_CMD_ISP        0x02
#define SYS_CMD_STATUS     0x03

/* 19b10000 / 19b10001 / 19b10002 / 19b10003, little-endian for WCH/BLE */
#define RGB_SERVICE_UUID128 \
    0x14, 0x12, 0x8a, 0x76, 0x04, 0xd1, 0x6c, 0x4f, \
    0x7e, 0x53, 0xf2, 0xe8, 0x00, 0x00, 0xb1, 0x19
#define RGB_CHAR_UUID128 \
    0x14, 0x12, 0x8a, 0x76, 0x04, 0xd1, 0x6c, 0x4f, \
    0x7e, 0x53, 0xf2, 0xe8, 0x01, 0x00, 0xb1, 0x19
#define RGB_STATUS_UUID128 \
    0x14, 0x12, 0x8a, 0x76, 0x04, 0xd1, 0x6c, 0x4f, \
    0x7e, 0x53, 0xf2, 0xe8, 0x02, 0x00, 0xb1, 0x19
#define RGB_COMMAND_UUID128 \
    0x14, 0x12, 0x8a, 0x76, 0x04, 0xd1, 0x6c, 0x4f, \
    0x7e, 0x53, 0xf2, 0xe8, 0x03, 0x00, 0xb1, 0x19

#endif
