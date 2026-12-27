import { CHAR_UUID, DEVICE_NAME, SERVICE_UUID, decodePacket, encodePacket } from "./protocol.js";

export function bluetoothSupport() {
  if (!window.isSecureContext) {
    return { ok: false, reason: "Web Bluetooth 需要 HTTPS 或 localhost。请用已发布的 HTTPS 页面打开。" };
  }
  if (!navigator.bluetooth) {
    return { ok: false, reason: "当前浏览器不支持 Web Bluetooth。请改用 macOS 或 Android 上的 Chrome / Edge。" };
  }
  return { ok: true, reason: "" };
}

export class FireflyBle {
  constructor({ onState, onStatus }) {
    this.onState = onState;
    this.onStatus = onStatus;
    this.device = null;
    this.characteristic = null;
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

    this.onStatus?.("正在扫描 Firefly…");
    this.device = await navigator.bluetooth.requestDevice({
      filters: [
        { namePrefix: DEVICE_NAME },
        { services: [SERVICE_UUID] },
      ],
      optionalServices: [SERVICE_UUID],
    });

    this.device.addEventListener("gattserverdisconnected", () => {
      this.characteristic = null;
      this.onStatus?.("已断开");
    });

    this.onStatus?.("正在连接 GATT…");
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

    this.onStatus?.(`已连接 ${this.device.name || DEVICE_NAME}`);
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
    this.onStatus?.("已断开");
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
      this.onStatus?.(`写入失败：${error.message || error}`);
    });
    return this.writeChain;
  }
}
