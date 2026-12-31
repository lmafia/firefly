#pragma once

#include <stdint.h>
#include "firefly_protocol.h"

enum FireflyLinkState : uint8_t {
  FIREFLY_SEARCHING = 0,
  FIREFLY_CONNECTING = 1,
  FIREFLY_CONNECTED = 2,
};

void fireflyBleBegin();
void fireflyBleSendControl(const uint8_t packet[FIREFLY_PKT_LEN]);
void fireflyBleSendShutdown();
FireflyLinkState fireflyBleState();
FireflyStatus fireflyBleStatus();
bool fireflyBleTakeConnectedEvent();
bool fireflyBleTakeDisconnectedEvent();
