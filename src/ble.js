import {
  CHAR_UUID,
  COMMAND_UUID,
  DEVICE_NAME,
  SERVICE_UUID,
  STATUS_UUID,
  decodePacket,
  decodeStatus,
  encodeCommand,
  encodePacket,
} from "./protocol.js";

export function bluetoothSupport() {
  if (!window.isSecureContext) {
    return { ok: false, reason: "Web Bluetooth needs HTTPS or localhost. Open the published HTTPS page." };
  }
  if (!navigator.bluetooth) {
    return { ok: false, reason: "This browser does not support Web Bluetooth. Use Chrome or Edge on macOS or Android." };
  }
  return { ok: true, reason: "" };
}

export class FireflyBle {
  constructor({ onState, onStatus, onTelemetry, onDisconnect }) {
    this.onState = onState;
    this.onStatus = onStatus;
    this.onTelemetry = onTelemetry;
    this.onDisconnect = onDisconnect;
    this.device = null;
    this.characteristic = null;
    this.statusCharacteristic = null;
    this.commandCharacteristic = null;
    this.writeChain = Promise.resolve();
    this.pending = null;
    this.timer = 0;
  }

  get connected() {
    return Boolean(this.device?.gatt?.connected && this.characteristic);
  }

  async connect() {
    const support = bluetoothSupport();
    if (!support.ok) {
      throw new Error(support.reason);
    }

    this.onStatus?.("Scanning for Firefly…");
    this.device = await navigator.bluetooth.requestDevice({
      filters: [
        { namePrefix: DEVICE_NAME },
        { services: [SERVICE_UUID] },
      ],
      optionalServices: [SERVICE_UUID],
    });

    this.device.addEventListener("gattserverdisconnected", () => {
      this.characteristic = null;
      this.statusCharacteristic = null;
      this.commandCharacteristic = null;
      this.onStatus?.("Disconnected");
      this.onDisconnect?.();
    });

    this.onStatus?.("Connecting…");
    const server = await this.device.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    this.characteristic = await service.getCharacteristic(CHAR_UUID);

    try {
      await this.characteristic.startNotifications();
      this.characteristic.addEventListener("characteristicvaluechanged", (event) => {
        const state = decodePacket(event.target.value);
        if (state) this.onState?.(state);
      });
    } catch {
      // Notify is optional; read/write still works.
    }

    try {
      const value = await this.characteristic.readValue();
      const state = decodePacket(value);
      if (state) this.onState?.(state);
    } catch {
      // Some stacks require notify-only first read; ignore.
    }

    this.onStatus?.("Reading device status…");
    try {
      this.statusCharacteristic = await service.getCharacteristic(STATUS_UUID);
      try {
        await this.statusCharacteristic.startNotifications();
        this.statusCharacteristic.addEventListener("characteristicvaluechanged", (event) => {
          const status = decodeStatus(event.target.value);
          if (status) this.onTelemetry?.(status);
        });
      } catch {
        // Status notify is optional if the read succeeds.
      }
      const statusValue = await this.statusCharacteristic.readValue();
      const status = decodeStatus(statusValue);
      if (status) this.onTelemetry?.(status);
    } catch {
      this.statusCharacteristic = null;
    }

    try {
      this.commandCharacteristic = await service.getCharacteristic(COMMAND_UUID);
    } catch {
      this.commandCharacteristic = null;
    }

    this.onStatus?.(`Synced, connected to ${this.device.name || DEVICE_NAME}`);
  }

  async sendCommand(opcode) {
    if (!this.commandCharacteristic) {
      throw new Error("This firmware has no system command channel. Flash v1.2.0 first.");
    }
    const payload = encodeCommand(opcode);
    if (this.commandCharacteristic.properties.writeWithoutResponse) {
      await this.commandCharacteristic.writeValueWithoutResponse(payload);
    } else {
      await this.commandCharacteristic.writeValue(payload);
    }
  }

  async disconnect() {
    this.pending = null;
    if (this.timer) {
      clearTimeout(this.timer);
      this.timer = 0;
    }
    if (this.device?.gatt?.connected) {
      this.device.gatt.disconnect();
    }
    this.characteristic = null;
    this.statusCharacteristic = null;
    this.commandCharacteristic = null;
    this.onStatus?.("Disconnected");
  }

  queueState(state, { immediate = false } = {}) {
    this.pending = state;
    if (immediate) {
      return this.flush();
    }
    if (!this.timer) {
      this.timer = window.setTimeout(() => {
        this.timer = 0;
        this.flush();
      }, 50);
    }
    return Promise.resolve();
  }

  flush() {
    const state = this.pending;
    this.pending = null;
    if (!state || !this.characteristic) {
      return Promise.resolve();
    }
    const payload = encodePacket(state);
    this.writeChain = this.writeChain.then(async () => {
      if (!this.characteristic) return;
      if (this.characteristic.properties.writeWithoutResponse) {
        await this.characteristic.writeValueWithoutResponse(payload);
      } else {
        await this.characteristic.writeValue(payload);
      }
    }).catch((error) => {
      this.onStatus?.(`Write failed: ${error.message || error}`);
    });
    return this.writeChain;
  }
}
