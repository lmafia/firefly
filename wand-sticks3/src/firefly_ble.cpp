#include "firefly_ble.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <string.h>

namespace {

NimBLEUUID kService(FIREFLY_SERVICE_UUID);
NimBLEUUID kCtrl(FIREFLY_CTRL_UUID);
NimBLEUUID kStatus(FIREFLY_STATUS_UUID);
NimBLEUUID kCommand(FIREFLY_COMMAND_UUID);

portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

volatile bool g_found = false;
NimBLEAddress g_found_addr;
volatile FireflyLinkState g_state = FIREFLY_SEARCHING;
volatile bool g_connected_event = false;
volatile bool g_disconnected_event = false;
FireflyStatus g_status = {};

uint8_t g_pending_ctrl[FIREFLY_PKT_LEN];
bool g_pending_ctrl_valid = false;
bool g_pending_shutdown = false;

NimBLEClient *g_client = nullptr;
NimBLERemoteCharacteristic *g_ctrl = nullptr;
NimBLERemoteCharacteristic *g_status_chr = nullptr;
NimBLERemoteCharacteristic *g_command = nullptr;

void setState(FireflyLinkState state) {
  portENTER_CRITICAL(&g_mux);
  g_state = state;
  portEXIT_CRITICAL(&g_mux);
}

void parseStatus(const uint8_t *data, size_t len) {
  if (data == nullptr || len < FIREFLY_STATUS_LEN) {
    return;
  }
  FireflyStatus next;
  next.valid = true;
  next.version_major = data[1];
  next.version_minor = data[2];
  next.version_patch = data[3];
  next.vdd_mv = (uint16_t)data[4] | ((uint16_t)data[5] << 8);
  next.battery = data[6];
  next.flags = data[14];
  next.low_battery_warn = (next.flags & FIREFLY_STATUS_FLAG_LOWBAT_WARN) != 0;
  portENTER_CRITICAL(&g_mux);
  g_status = next;
  portEXIT_CRITICAL(&g_mux);
}

void onStatusNotify(NimBLERemoteCharacteristic *, uint8_t *data, size_t len, bool) {
  parseStatus(data, len);
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *device) override {
    if (device == nullptr || g_found) {
      return;
    }
    const bool name_hit = device->haveName() && device->getName().find(FIREFLY_NAME) != std::string::npos;
    const bool uuid_hit = device->isAdvertisingService(kService);
    if (!name_hit && !uuid_hit) {
      return;
    }
    g_found_addr = device->getAddress();
    g_found = true;
    NimBLEDevice::getScan()->stop();
  }

  void onScanEnd(const NimBLEScanResults &, int) override {}
} scanCallbacks;

class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *, int) override {
    g_ctrl = nullptr;
    g_status_chr = nullptr;
    g_command = nullptr;
    portENTER_CRITICAL(&g_mux);
    g_status.valid = false;
    g_disconnected_event = true;
    g_state = FIREFLY_SEARCHING;
    portEXIT_CRITICAL(&g_mux);
  }
} clientCallbacks;

bool writeBytes(NimBLERemoteCharacteristic *chr, const uint8_t *data, size_t len) {
  if (chr == nullptr || !chr->getClient()->isConnected()) {
    return false;
  }
  if (chr->canWriteNoResponse()) {
    return chr->writeValue(data, len, false);
  }
  return chr->writeValue(data, len, true);
}

bool connectFound() {
  setState(FIREFLY_CONNECTING);
  if (g_client == nullptr) {
    g_client = NimBLEDevice::createClient();
    g_client->setClientCallbacks(&clientCallbacks, false);
    g_client->setConnectionParams(12, 24, 0, 200);
    g_client->setConnectTimeout(4000);
  }

  if (!g_client->connect(g_found_addr)) {
    setState(FIREFLY_SEARCHING);
    return false;
  }

  NimBLERemoteService *svc = g_client->getService(kService);
  if (svc == nullptr) {
    g_client->disconnect();
    setState(FIREFLY_SEARCHING);
    return false;
  }

  g_ctrl = svc->getCharacteristic(kCtrl);
  g_status_chr = svc->getCharacteristic(kStatus);
  g_command = svc->getCharacteristic(kCommand);
  if (g_ctrl == nullptr) {
    g_client->disconnect();
    setState(FIREFLY_SEARCHING);
    return false;
  }

  if (g_status_chr != nullptr) {
    if (g_status_chr->canNotify()) {
      g_status_chr->subscribe(true, onStatusNotify);
    }
    if (g_status_chr->canRead()) {
      NimBLEAttValue value = g_status_chr->readValue();
      parseStatus(value.data(), value.size());
    }
  }

  if (g_command != nullptr) {
    const uint8_t req[3] = {FIREFLY_CMD_MAGIC0, FIREFLY_CMD_MAGIC1, FIREFLY_CMD_STATUS};
    writeBytes(g_command, req, sizeof(req));
  }

  portENTER_CRITICAL(&g_mux);
  g_state = FIREFLY_CONNECTED;
  g_connected_event = true;
  portEXIT_CRITICAL(&g_mux);
  return true;
}

void startScan() {
  g_found = false;
  setState(FIREFLY_SEARCHING);
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(80);
  scan->setWindow(60);
  scan->start(0, false, true);
}

void bleTask(void *) {
  startScan();
  for (;;) {
    if (g_client != nullptr && g_client->isConnected()) {
      uint8_t ctrl[FIREFLY_PKT_LEN];
      bool send_ctrl = false;
      bool send_shutdown = false;
      portENTER_CRITICAL(&g_mux);
      if (g_pending_ctrl_valid) {
        memcpy(ctrl, g_pending_ctrl, FIREFLY_PKT_LEN);
        g_pending_ctrl_valid = false;
        send_ctrl = true;
      }
      if (g_pending_shutdown) {
        g_pending_shutdown = false;
        send_shutdown = true;
      }
      portEXIT_CRITICAL(&g_mux);

      if (send_ctrl) {
        writeBytes(g_ctrl, ctrl, FIREFLY_PKT_LEN);
      }
      if (send_shutdown) {
        const uint8_t cmd[3] = {FIREFLY_CMD_MAGIC0, FIREFLY_CMD_MAGIC1, FIREFLY_CMD_SHUTDOWN};
        writeBytes(g_command, cmd, sizeof(cmd));
      }
    } else if (g_found) {
      g_found = false;
      if (!connectFound()) {
        startScan();
      }
    } else if (!NimBLEDevice::getScan()->isScanning()) {
      startScan();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

}  // namespace

void fireflyBleBegin() {
  NimBLEDevice::init("FireflyWand");
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  xTaskCreatePinnedToCore(bleTask, "firefly-ble", 8192, nullptr, 1, nullptr, 0);
}

void fireflyBleSendControl(const uint8_t packet[FIREFLY_PKT_LEN]) {
  portENTER_CRITICAL(&g_mux);
  memcpy(g_pending_ctrl, packet, FIREFLY_PKT_LEN);
  g_pending_ctrl_valid = true;
  portEXIT_CRITICAL(&g_mux);
}

void fireflyBleSendShutdown() {
  portENTER_CRITICAL(&g_mux);
  g_pending_shutdown = true;
  portEXIT_CRITICAL(&g_mux);
}

FireflyLinkState fireflyBleState() {
  portENTER_CRITICAL(&g_mux);
  FireflyLinkState state = g_state;
  portEXIT_CRITICAL(&g_mux);
  return state;
}

FireflyStatus fireflyBleStatus() {
  portENTER_CRITICAL(&g_mux);
  FireflyStatus status = g_status;
  portEXIT_CRITICAL(&g_mux);
  return status;
}

bool fireflyBleTakeConnectedEvent() {
  portENTER_CRITICAL(&g_mux);
  bool hit = g_connected_event;
  g_connected_event = false;
  portEXIT_CRITICAL(&g_mux);
  return hit;
}

bool fireflyBleTakeDisconnectedEvent() {
  portENTER_CRITICAL(&g_mux);
  bool hit = g_disconnected_event;
  g_disconnected_event = false;
  portEXIT_CRITICAL(&g_mux);
  return hit;
}
