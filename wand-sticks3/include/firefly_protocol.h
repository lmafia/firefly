#pragma once

#include <stdint.h>

// Firefly v1.2.2 GATT, copied from firmware/ch592d-v1/src/board.h and src/protocol.js.
// Control payload: [mode, r, g, b, brightness, breath_period_ds, breath_start, breath_end]
// mode: 0 OFF, 1 SOLID, 2 BREATH, 3 RAINBOW, 4 STROBE

static const char *FIREFLY_NAME = "Firefly";
static const char *FIREFLY_SERVICE_UUID = "19b10000-e8f2-537e-4f6c-d104768a1214";
static const char *FIREFLY_CTRL_UUID = "19b10001-e8f2-537e-4f6c-d104768a1214";
static const char *FIREFLY_STATUS_UUID = "19b10002-e8f2-537e-4f6c-d104768a1214";
static const char *FIREFLY_COMMAND_UUID = "19b10003-e8f2-537e-4f6c-d104768a1214";

static const uint8_t FIREFLY_MODE_OFF = 0;
static const uint8_t FIREFLY_MODE_SOLID = 1;
static const uint8_t FIREFLY_MODE_BREATH = 2;
static const uint8_t FIREFLY_MODE_RAINBOW = 3;
static const uint8_t FIREFLY_MODE_STROBE = 4;

static const uint8_t FIREFLY_PKT_LEN = 8;
static const uint8_t FIREFLY_STATUS_LEN = 16;
static const uint8_t FIREFLY_CMD_MAGIC0 = 0x46;
static const uint8_t FIREFLY_CMD_MAGIC1 = 0x46;
static const uint8_t FIREFLY_CMD_SHUTDOWN = 0x01;
static const uint8_t FIREFLY_CMD_STATUS = 0x03;
static const uint8_t FIREFLY_STATUS_FLAG_LOWBAT_WARN = 0x40;
static const uint16_t FIREFLY_LOWBAT_WARN_MV = 3180;

struct FireflyStatus {
  bool valid;
  uint8_t version_major;
  uint8_t version_minor;
  uint8_t version_patch;
  uint16_t vdd_mv;
  uint8_t battery;
  uint8_t flags;
  bool low_battery_warn;
};
