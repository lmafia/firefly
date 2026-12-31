import { FireflyBle, bluetoothSupport } from "./ble.js";
import {
  BREATH_DEFAULTS,
  MODES,
  PRESETS,
  SYS_CMD_ISP,
  SYS_CMD_SHUTDOWN,
  SYS_CMD_STATUS,
  batteryLabel,
  FIREFLY_GLOW,
  FIREFLY_GLOW_DEFAULTS,
  breathLevel,
  fireflyLevel,
  isFireflyGlow,
  clampBreathPeriod,
  clampByte,
  formatUptime,
  gamma8,
  hsvToRgb,
  resetReasonLabel,
  rgbToHex,
  rgbToHsv,
} from "./protocol.js";

const state = {
  mode: 2,
  r: FIREFLY_GLOW.r,
  g: FIREFLY_GLOW.g,
  b: FIREFLY_GLOW.b,
  brightness: 200,
  breathPeriodDs: FIREFLY_GLOW_DEFAULTS.breathPeriodDs,
  breathStart: FIREFLY_GLOW_DEFAULTS.breathStart,
  breathEnd: FIREFLY_GLOW_DEFAULTS.breathEnd,
};

const els = {
  statusDot: document.getElementById("statusDot"),
  statusText: document.getElementById("statusText"),
  statusHint: document.getElementById("statusHint"),
  connectBtn: document.getElementById("connectBtn"),
  disconnectBtn: document.getElementById("disconnectBtn"),
  nail: document.getElementById("nailPreview"),
  bgGlow: document.getElementById("bgGlow"),
  colorHex: document.getElementById("colorHex"),
  modeLabel: document.getElementById("modeLabel"),
  nativeColor: document.getElementById("nativeColor"),
  wheel: document.getElementById("wheel"),
  sliderR: document.getElementById("sliderR"),
  sliderG: document.getElementById("sliderG"),
  sliderB: document.getElementById("sliderB"),
  valR: document.getElementById("valR"),
  valG: document.getElementById("valG"),
  valB: document.getElementById("valB"),
  sliderBri: document.getElementById("sliderBri"),
  briLabel: document.getElementById("briLabel"),
  sliderBreathPeriod: document.getElementById("sliderBreathPeriod"),
  breathPeriodLabel: document.getElementById("breathPeriodLabel"),
  sliderBreathStart: document.getElementById("sliderBreathStart"),
  breathStartLabel: document.getElementById("breathStartLabel"),
  sliderBreathEnd: document.getElementById("sliderBreathEnd"),
  breathEndLabel: document.getElementById("breathEndLabel"),
  presets: document.getElementById("presets"),
  modes: document.getElementById("modes"),
  firmwareToggle: document.getElementById("firmwareToggle"),
  firmwareDrawer: document.getElementById("firmwareDrawer"),
  copyCmd: document.getElementById("copyCmd"),
  flashCmd: document.getElementById("flashCmd"),
  toast: document.getElementById("toast"),
  batteryBadge: document.getElementById("batteryBadge"),
  fwVersion: document.getElementById("fwVersion"),
  vddText: document.getElementById("vddText"),
  uptimeText: document.getElementById("uptimeText"),
  resetText: document.getElementById("resetText"),
  linkText: document.getElementById("linkText"),
  syncText: document.getElementById("syncText"),
  shutdownBtn: document.getElementById("shutdownBtn"),
  ispBtn: document.getElementById("ispBtn"),
};

const ble = new FireflyBle({
  onState: applyRemoteState,
  onStatus: setStatus,
  onTelemetry: applyTelemetry,
  onDisconnect: resetTelemetry,
});

let applyingRemote = false;
let wheelHue = 32;
let wheelSat = 0.65;

function showToast(text) {
  els.toast.hidden = false;
  els.toast.textContent = text;
}

function setStatus(text) {
  els.statusText.textContent = text;
  const connected = ble.connected;
  els.statusDot.classList.toggle("on", connected);
  els.connectBtn.disabled = connected;
  els.disconnectBtn.disabled = !connected;
  els.shutdownBtn.disabled = !connected;
  els.ispBtn.disabled = !connected;
  els.linkText.textContent = connected ? "已连接" : "未连接";
  if (text.includes("同步成功")) showToast("同步成功");
  else if (text.includes("扫描")) showToast("扫描中");
  else if (text.includes("正在连接")) showToast("连接中");
  else if (text.includes("读取设备状态")) showToast("读取状态中");
  else showToast(text);
}

function resetTelemetry() {
  els.batteryBadge.textContent = "未同步";
  els.batteryBadge.className = "badge";
  els.fwVersion.textContent = "—";
  els.vddText.textContent = "—";
  els.uptimeText.textContent = "—";
  els.resetText.textContent = "—";
  els.linkText.textContent = "未连接";
  els.syncText.textContent = "等待连接";
  els.shutdownBtn.disabled = true;
  els.ispBtn.disabled = true;
}

function applyTelemetry(status) {
  const warn = status.lowBatteryWarn || status.battery === 1;
  const label = batteryLabel(status.battery, status.lowBatteryWarn);
  els.fwVersion.textContent = `v${status.version}`;
  els.vddText.textContent = `${status.vddMv} mV`;
  els.uptimeText.textContent = formatUptime(status.uptimeSec);
  els.resetText.textContent = resetReasonLabel(status.resetReason);
  els.batteryBadge.textContent = label;
  els.batteryBadge.className = `badge ${status.battery === 2 ? "bad" : warn ? "warn" : "ok"}`;
  els.linkText.textContent = ble.connected ? "已连接" : "未连接";
  els.syncText.textContent = status.idleLeftSec
    ? `已同步 · 空闲关机还剩 ${formatUptime(status.idleLeftSec)}`
    : "已同步";
}

function brightnessPercent(value = state.brightness) {
  return Math.round((value / 255) * 100);
}

function percentToByte(percent) {
  return clampByte((Number(percent) / 100) * 255);
}

function breathPeriodText() {
  return `${(state.breathPeriodDs / 10).toFixed(1)} s`;
}

function render() {
  const hex = rgbToHex(state.r, state.g, state.b);
  const pct = brightnessPercent();
  const mode = MODES.find((item) => item.id === state.mode) || MODES[0];
  els.sliderR.value = String(state.r);
  els.sliderG.value = String(state.g);
  els.sliderB.value = String(state.b);
  els.valR.textContent = String(state.r);
  els.valG.textContent = String(state.g);
  els.valB.textContent = String(state.b);
  els.sliderBri.value = String(pct);
  els.briLabel.textContent = `${pct}%`;
  els.sliderBreathPeriod.value = String(state.breathPeriodDs);
  els.breathPeriodLabel.textContent = breathPeriodText();
  els.sliderBreathStart.value = String(brightnessPercent(state.breathStart));
  els.breathStartLabel.textContent = `${brightnessPercent(state.breathStart)}%`;
  els.sliderBreathEnd.value = String(brightnessPercent(state.breathEnd));
  els.breathEndLabel.textContent = `${brightnessPercent(state.breathEnd)}%`;
  els.nativeColor.value = hex;
  els.colorHex.textContent = hex.toUpperCase();
  els.modeLabel.textContent = `${mode.label} · 亮度 ${pct}%`;
  els.nail.style.setProperty("--nail", hex);
  if (state.mode !== 2) {
    els.nail.style.setProperty("--bri", String(state.mode === 0 ? 0.18 : Math.max(0.12, state.brightness / 255)));
  }
  els.nail.dataset.mode = String(state.mode);
  els.bgGlow.style.setProperty("--glow", hex);
  document.querySelectorAll(".mode").forEach((btn) => {
    btn.classList.toggle("active", Number(btn.dataset.mode) === state.mode);
  });
  drawWheel();
}

function send(immediate = false) {
  if (applyingRemote) return;
  const pending = ble.queueState({ ...state }, { immediate });
  if (immediate && ble.connected) {
    pending.then(() => showToast("指令已发送"));
  }
}

function applyRemoteState(next) {
  applyingRemote = true;
  state.mode = next.mode;
  state.r = next.r;
  state.g = next.g;
  state.b = next.b;
  state.brightness = next.brightness;
  state.breathPeriodDs = clampBreathPeriod(next.breathPeriodDs);
  state.breathStart = clampByte(next.breathStart);
  state.breathEnd = clampByte(next.breathEnd);
  const hsv = rgbToHsv(state.r, state.g, state.b);
  wheelHue = hsv.h;
  wheelSat = hsv.s;
  render();
  applyingRemote = false;
}

function setRgb(r, g, b, { keepMode = true } = {}) {
  state.r = clampByte(r);
  state.g = clampByte(g);
  state.b = clampByte(b);
  if (!keepMode && state.mode === 0) state.mode = 1;
  const hsv = rgbToHsv(state.r, state.g, state.b);
  wheelHue = hsv.h;
  wheelSat = hsv.s || wheelSat;
  render();
  send();
}

function drawWheel() {
  const canvas = els.wheel;
  const ctx = canvas.getContext("2d");
  const { width, height } = canvas;
  const cx = width / 2;
  const cy = height / 2;
  const radius = Math.min(cx, cy) - 8;
  const image = ctx.createImageData(width, height);
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) {
      const dx = x - cx;
      const dy = y - cy;
      const dist = Math.sqrt(dx * dx + dy * dy);
      const i = (y * width + x) * 4;
      if (dist <= radius) {
        const h = (Math.atan2(dy, dx) * 180) / Math.PI + 180;
        const s = dist / radius;
        const rgb = hsvToRgb(h, s, 1);
        image.data[i] = rgb.r;
        image.data[i + 1] = rgb.g;
        image.data[i + 2] = rgb.b;
        image.data[i + 3] = 255;
      } else {
        image.data[i + 3] = 0;
      }
    }
  }
  ctx.putImageData(image, 0, 0);
  const angle = ((wheelHue - 180) * Math.PI) / 180;
  const px = cx + Math.cos(angle) * wheelSat * radius;
  const py = cy + Math.sin(angle) * wheelSat * radius;
  ctx.beginPath();
  ctx.arc(px, py, 9, 0, Math.PI * 2);
  ctx.strokeStyle = "#fff";
  ctx.lineWidth = 3;
  ctx.stroke();
}

function pickWheel(event) {
  const rect = els.wheel.getBoundingClientRect();
  const x = ((event.clientX - rect.left) / rect.width) * els.wheel.width;
  const y = ((event.clientY - rect.top) / rect.height) * els.wheel.height;
  const cx = els.wheel.width / 2;
  const cy = els.wheel.height / 2;
  const dx = x - cx;
  const dy = y - cy;
  const radius = Math.min(cx, cy) - 8;
  const dist = Math.min(radius, Math.sqrt(dx * dx + dy * dy));
  wheelHue = (Math.atan2(dy, dx) * 180) / Math.PI + 180;
  wheelSat = dist / radius;
  const rgb = hsvToRgb(wheelHue, wheelSat, 1);
  setRgb(rgb.r, rgb.g, rgb.b, { keepMode: false });
}

function bindWheel() {
  let dragging = false;
  els.wheel.addEventListener("pointerdown", (event) => {
    dragging = true;
    els.wheel.setPointerCapture(event.pointerId);
    pickWheel(event);
  });
  els.wheel.addEventListener("pointermove", (event) => {
    if (dragging) pickWheel(event);
  });
  els.wheel.addEventListener("pointerup", () => {
    dragging = false;
    send(true);
  });
}

function buildPresets() {
  els.presets.innerHTML = "";
  PRESETS.forEach((preset) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "preset";
    btn.innerHTML = `<i style="background:${rgbToHex(preset.r, preset.g, preset.b)}"></i>${preset.name}`;
    btn.addEventListener("click", () => {
      if (state.mode === 0) state.mode = 1;
      setRgb(preset.r, preset.g, preset.b);
      send(true);
    });
    els.presets.appendChild(btn);
  });
}

function buildModes() {
  els.modes.innerHTML = "";
  MODES.forEach((mode) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "mode";
    btn.dataset.mode = String(mode.id);
    btn.textContent = mode.label;
    btn.addEventListener("click", () => {
      state.mode = mode.id;
      render();
      send(true);
    });
    els.modes.appendChild(btn);
  });
}

function bindUi() {
  const support = bluetoothSupport();
  if (!support.ok) {
    els.statusHint.textContent = support.reason;
  }

  els.connectBtn.addEventListener("click", async () => {
    try {
      await ble.connect();
      setStatus(`同步成功，已连接 ${ble.device?.name || "Firefly"}`);
      try {
        await ble.sendCommand(SYS_CMD_STATUS);
      } catch {
        // Older firmware can still control the LED without the status command.
      }
    } catch (error) {
      if (error?.name === "NotFoundError") {
        setStatus("已取消选择设备");
      } else {
        setStatus(error.message || "连接失败");
      }
      const supportNow = bluetoothSupport();
      if (!supportNow.ok) {
        els.statusHint.textContent = "请使用 Chrome 或 Edge（macOS / Android），并通过 HTTPS 打开本页。";
      }
    }
  });

  els.disconnectBtn.addEventListener("click", async () => {
    await ble.disconnect();
    resetTelemetry();
    setStatus("未连接");
  });

  els.shutdownBtn.addEventListener("click", async () => {
    const ok = window.confirm("确认远程深度关机？板子会红闪 2 下，然后进入微安级关机。再按 SW1 可唤醒。");
    if (!ok) return;
    try {
      showToast("正在进入深睡");
      await ble.sendCommand(SYS_CMD_SHUTDOWN);
      showToast("正在进入深睡");
    } catch (error) {
      showToast(error.message || "关机指令发送失败");
    }
  });

  els.ispBtn.addEventListener("click", async () => {
    const ok = window.confirm("确认进入 USB 烧录模式？板子会白闪 3 下。随后请运行：~/.local/bin/wchisp flash ~/firefly/firmware/ch592d-v1/firefly.hex");
    if (!ok) return;
    try {
      showToast("正在进入 USB 烧录模式");
      await ble.sendCommand(SYS_CMD_ISP);
      showToast("正在进入 USB 烧录模式，请运行 ~/.local/bin/wchisp flash ~/firefly/firmware/ch592d-v1/firefly.hex");
    } catch (error) {
      showToast(error.message || "烧录指令发送失败");
    }
  });

  ["sliderR", "sliderG", "sliderB"].forEach((id) => {
    els[id].addEventListener("input", () => {
      setRgb(els.sliderR.value, els.sliderG.value, els.sliderB.value, { keepMode: false });
    });
    els[id].addEventListener("change", () => send(true));
  });

  els.sliderBri.addEventListener("input", () => {
    state.brightness = clampByte((Number(els.sliderBri.value) / 100) * 255);
    render();
    send();
  });
  els.sliderBri.addEventListener("change", () => send(true));

  els.sliderBreathPeriod.addEventListener("input", () => {
    state.breathPeriodDs = clampBreathPeriod(els.sliderBreathPeriod.value);
    render();
    send();
  });
  els.sliderBreathPeriod.addEventListener("change", () => send(true));

  els.sliderBreathStart.addEventListener("input", () => {
    state.breathStart = percentToByte(els.sliderBreathStart.value);
    render();
    send();
  });
  els.sliderBreathStart.addEventListener("change", () => send(true));

  els.sliderBreathEnd.addEventListener("input", () => {
    state.breathEnd = percentToByte(els.sliderBreathEnd.value);
    render();
    send();
  });
  els.sliderBreathEnd.addEventListener("change", () => send(true));

  els.nativeColor.addEventListener("input", () => {
    const hex = els.nativeColor.value;
    setRgb(
      parseInt(hex.slice(1, 3), 16),
      parseInt(hex.slice(3, 5), 16),
      parseInt(hex.slice(5, 7), 16),
      { keepMode: false },
    );
  });

  els.firmwareToggle.addEventListener("click", () => {
    const open = els.firmwareDrawer.hidden;
    els.firmwareDrawer.hidden = !open;
    els.firmwareToggle.setAttribute("aria-expanded", String(open));
    els.firmwareToggle.querySelector("span").textContent = open ? "收起" : "展开";
  });

  els.copyCmd.addEventListener("click", async () => {
    try {
      await navigator.clipboard.writeText(els.flashCmd.textContent);
      els.copyCmd.textContent = "已复制";
      setTimeout(() => {
        els.copyCmd.textContent = "复制烧录命令";
      }, 1200);
    } catch {
      els.copyCmd.textContent = "请手动复制";
    }
  });
}

function animatePreview(now) {
  if (state.mode === 2) {
    const periodMs = state.breathPeriodDs * 100;
    const level = isFireflyGlow(state.r, state.g, state.b)
      ? fireflyLevel(now / periodMs, state.breathStart, state.breathEnd)
      : breathLevel(now / periodMs, state.breathStart, state.breathEnd);
    const envelope = gamma8(level) / 255;
    const bri = envelope * (state.brightness / 255);
    els.nail.style.setProperty("--bri", String(Math.max(0.04, bri)));
  }
  requestAnimationFrame(animatePreview);
}

buildPresets();
buildModes();
bindWheel();
bindUi();
render();
resetTelemetry();
setStatus("未连接");
requestAnimationFrame(animatePreview);
