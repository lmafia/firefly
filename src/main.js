import { FireflyBle, bluetoothSupport } from "./ble.js";
import {
  FIREFLY_GLOW,
  FIREFLY_GLOW_DEFAULTS,
  MODES,
  PRESETS,
  SCENE_PRESETS,
  SYS_CMD_ISP,
  SYS_CMD_SHUTDOWN,
  SYS_CMD_STATUS,
  TEMPOS,
  batteryLabel,
  breathLevel,
  clampBreathPeriod,
  clampByte,
  decodeStatus,
  fireflyLevel,
  formatUptime,
  gamma8,
  hsvToRgb,
  isFireflyGlow,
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
  statusPill: document.getElementById("statusPill"),
  connectBtn: document.getElementById("connectBtn"),
  disconnectBtn: document.getElementById("disconnectBtn"),
  firefly: document.getElementById("firefly"),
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
  breathPanel: document.getElementById("breathPanel"),
  scenes: document.getElementById("scenes"),
  swatches: document.getElementById("swatches"),
  modes: document.getElementById("modes"),
  tempos: document.getElementById("tempos"),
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
  refreshBtn: document.getElementById("refreshBtn"),
  shutdownBtn: document.getElementById("shutdownBtn"),
  ispBtn: document.getElementById("ispBtn"),
};

const ble = new FireflyBle({
  onState: applyRemoteState,
  onStatus: setStatus,
  onTelemetry: applyTelemetry,
  onDisconnect: resetTelemetry,
});

const reduceMotion = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
let applyingRemote = false;
let wheelHue = 78;
let wheelSat = 0.89;
let toastTimer = 0;

function showToast(text) {
  els.toast.hidden = false;
  els.toast.textContent = text;
  window.clearTimeout(toastTimer);
  toastTimer = window.setTimeout(() => {
    els.toast.hidden = true;
  }, 2200);
}

function setConnectedUi(connected) {
  els.statusDot.classList.toggle("on", connected);
  els.connectBtn.hidden = connected;
  els.disconnectBtn.hidden = !connected;
  els.connectBtn.disabled = connected;
  els.disconnectBtn.disabled = !connected;
  els.refreshBtn.disabled = !connected;
  els.shutdownBtn.disabled = !connected;
  els.ispBtn.disabled = !connected;
  els.linkText.textContent = connected ? "已连接" : "未连接";
}

function setStatus(text) {
  els.statusText.textContent = text;
  setConnectedUi(ble.connected);
  if (text.includes("同步成功")) showToast("同步成功");
  else if (text.includes("扫描")) showToast("扫描中");
  else if (text.includes("正在连接")) showToast("连接中");
  else if (text.includes("读取设备状态")) showToast("读取状态中");
  else showToast(text);
}

function resetTelemetry() {
  els.batteryBadge.hidden = true;
  els.batteryBadge.className = "badge";
  els.batteryBadge.textContent = "需充电";
  els.fwVersion.textContent = "—";
  els.vddText.textContent = "VDD33 —";
  els.vddText.className = "vdd tabular";
  els.uptimeText.textContent = "—";
  els.resetText.textContent = "—";
  els.linkText.textContent = "未连接";
  els.syncText.textContent = "等待连接";
  setConnectedUi(false);
}

function applyTelemetry(status) {
  const warn = status.lowBatteryWarn || status.battery === 1;
  const critical = status.battery === 2;
  const label = batteryLabel(status.battery, status.lowBatteryWarn);
  els.fwVersion.textContent = `v${status.version}`;
  els.vddText.textContent = `VDD33 ${status.vddMv} mV`;
  els.vddText.className = `vdd tabular${critical ? " bad" : warn ? " warn" : ""}`;
  els.uptimeText.textContent = formatUptime(status.uptimeSec);
  els.resetText.textContent = resetReasonLabel(status.resetReason);
  els.batteryBadge.hidden = !(warn || critical);
  els.batteryBadge.textContent = label;
  els.batteryBadge.className = `badge ${critical ? "bad" : "warn"}`;
  els.linkText.textContent = ble.connected ? "已连接" : "未连接";
  els.syncText.textContent = status.idleLeftSec
    ? `空闲关机 ${formatUptime(status.idleLeftSec)}`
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

function fillSlider(input, min, max) {
  const pct = ((Number(input.value) - min) / (max - min)) * 100;
  input.style.setProperty("--fill", `${pct}%`);
}

function sceneIsActive(scene) {
  if (scene.mode === 0) return state.mode === 0;
  if (scene.mode === 3) return state.mode === 3;
  return state.mode === 2 && state.r === scene.r && state.g === scene.g && state.b === scene.b;
}

function render() {
  const hex = rgbToHex(state.r, state.g, state.b);
  const pct = brightnessPercent();
  const mode = MODES.find((item) => item.id === state.mode) || MODES[0];
  const firefly = state.mode === 2 && isFireflyGlow(state.r, state.g, state.b);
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
  els.modeLabel.textContent = `${firefly ? "萤光" : mode.label} · 亮度 ${pct}%`;
  setGlowColor(state.r, state.g, state.b);
  els.firefly.dataset.mode = String(state.mode);
  if (state.mode !== 2 && state.mode !== 3 && state.mode !== 4) {
    const rest = state.mode === 0 ? 0.04 : Math.max(0.16, state.brightness / 255);
    els.firefly.style.setProperty("--bri", String(rest));
  }
  document.documentElement.style.setProperty("--glow-a", state.mode === 0 ? "0.08" : "0.28");
  els.breathPanel.hidden = state.mode !== 2;
  document.querySelectorAll(".mode").forEach((btn) => {
    btn.classList.toggle("active", Number(btn.dataset.mode) === state.mode);
  });
  document.querySelectorAll(".chip").forEach((btn) => {
    const scene = SCENE_PRESETS.find((item) => item.name === btn.dataset.scene);
    btn.classList.toggle("active", Boolean(scene && sceneIsActive(scene)));
  });
  document.querySelectorAll(".tempo-btn").forEach((btn) => {
    btn.classList.toggle("active", Number(btn.dataset.period) === state.breathPeriodDs);
  });
  fillSlider(els.sliderBri, 0, 100);
  fillSlider(els.sliderBreathPeriod, 5, 100);
  fillSlider(els.sliderBreathStart, 0, 100);
  fillSlider(els.sliderBreathEnd, 0, 100);
  fillSlider(els.sliderR, 0, 255);
  fillSlider(els.sliderG, 0, 255);
  fillSlider(els.sliderB, 0, 255);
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

function applyScene(scene) {
  if (scene.mode === 0) {
    state.mode = 0;
  } else {
    state.mode = scene.mode;
    state.r = scene.r;
    state.g = scene.g;
    state.b = scene.b;
    state.breathPeriodDs = clampBreathPeriod(scene.breathPeriodDs);
    state.breathStart = clampByte(scene.breathStart);
    state.breathEnd = clampByte(scene.breathEnd);
    const hsv = rgbToHsv(state.r, state.g, state.b);
    wheelHue = hsv.h;
    wheelSat = hsv.s || wheelSat;
  }
  render();
  send(true);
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

function buildScenes() {
  els.scenes.innerHTML = "";
  SCENE_PRESETS.forEach((scene) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "chip";
    btn.dataset.scene = scene.name;
    const swatch = scene.mode === 0 ? "#3a3324" : rgbToHex(scene.r, scene.g, scene.b);
    btn.innerHTML = `<i style="background:${swatch};color:${swatch}"></i>${scene.name}`;
    btn.addEventListener("click", () => applyScene(scene));
    els.scenes.appendChild(btn);
  });
}

function buildSwatches() {
  els.swatches.innerHTML = "";
  PRESETS.forEach((preset) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "swatch";
    btn.title = preset.name;
    btn.setAttribute("aria-label", preset.name);
    const hex = rgbToHex(preset.r, preset.g, preset.b);
    btn.innerHTML = `<i style="background:${hex};color:${hex}"></i><span>${preset.name}</span>`;
    btn.addEventListener("click", () => {
      if (state.mode === 0) state.mode = 1;
      setRgb(preset.r, preset.g, preset.b);
      send(true);
    });
    els.swatches.appendChild(btn);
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

function buildTempos() {
  els.tempos.innerHTML = "";
  TEMPOS.forEach((tempo) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "tempo-btn";
    btn.dataset.period = String(tempo.periodDs);
    btn.textContent = tempo.name;
    btn.addEventListener("click", () => {
      state.breathPeriodDs = tempo.periodDs;
      if (state.mode !== 2) state.mode = 2;
      render();
      send(true);
    });
    els.tempos.appendChild(btn);
  });
}

function bindConfirm(btn, idleLabel, confirmLabel, action) {
  let timer = 0;
  const reset = () => {
    btn.dataset.armed = "0";
    btn.textContent = idleLabel;
    btn.classList.remove("armed");
  };
  btn.addEventListener("click", async () => {
    if (btn.disabled) return;
    if (btn.dataset.armed !== "1") {
      btn.dataset.armed = "1";
      btn.textContent = confirmLabel;
      btn.classList.add("armed");
      window.clearTimeout(timer);
      timer = window.setTimeout(reset, 2800);
      return;
    }
    window.clearTimeout(timer);
    reset();
    await action();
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

  els.refreshBtn.addEventListener("click", async () => {
    try {
      showToast("正在刷新状态");
      await ble.sendCommand(SYS_CMD_STATUS);
      if (ble.statusCharacteristic) {
        const statusValue = await ble.statusCharacteristic.readValue();
        const status = decodeStatus(statusValue);
        if (status) applyTelemetry(status);
      }
      showToast("状态已刷新");
    } catch (error) {
      showToast(error.message || "刷新失败");
    }
  });

  bindConfirm(els.shutdownBtn, "深度关机", "再点一次确认关机", async () => {
    try {
      showToast("正在进入深睡");
      await ble.sendCommand(SYS_CMD_SHUTDOWN);
      showToast("正在进入深睡");
    } catch (error) {
      showToast(error.message || "关机指令发送失败");
    }
  });

  bindConfirm(els.ispBtn, "进入 USB 烧录", "再点一次确认烧录", async () => {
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

function setGlowColor(r, g, b) {
  const hex = rgbToHex(r, g, b);
  const rgb = `${r}, ${g}, ${b}`;
  els.firefly.style.setProperty("--orb", rgb);
  document.documentElement.style.setProperty("--glow", hex);
  document.documentElement.style.setProperty("--glow-rgb", rgb);
  els.bgGlow.style.setProperty("--glow-rgb", rgb);
}

function animatePreview(now) {
  const briScale = state.brightness / 255;
  if (state.mode === 2) {
    const periodMs = state.breathPeriodDs * 100;
    const level = isFireflyGlow(state.r, state.g, state.b)
      ? fireflyLevel(now / periodMs, state.breathStart, state.breathEnd)
      : breathLevel(now / periodMs, state.breathStart, state.breathEnd);
    const envelope = gamma8(level) / 255;
    const bri = envelope * briScale;
    els.firefly.style.setProperty("--bri", String(Math.max(0.05, bri)));
    document.documentElement.style.setProperty("--glow-a", String(0.1 + bri * 0.28));
  } else if (state.mode === 3) {
    const hue = reduceMotion ? 0 : (now / 28) % 360;
    const rgb = hsvToRgb(hue, 0.72, 1);
    setGlowColor(rgb.r, rgb.g, rgb.b);
    const shimmer = reduceMotion ? 0.78 : 0.55 + 0.25 * (0.5 + 0.5 * Math.sin(now / 420));
    els.firefly.style.setProperty("--bri", String(Math.max(0.12, shimmer * briScale)));
    document.documentElement.style.setProperty("--glow-a", String(0.16 + shimmer * 0.18));
  } else if (state.mode === 4) {
    const on = reduceMotion ? true : Math.floor(now / 360) % 2 === 0;
    const bri = on ? Math.max(0.16, briScale) : 0.05;
    els.firefly.style.setProperty("--bri", String(bri));
    document.documentElement.style.setProperty("--glow-a", on ? "0.28" : "0.08");
  } else if (state.mode === 1) {
    els.firefly.style.setProperty("--bri", String(Math.max(0.16, briScale)));
  } else {
    els.firefly.style.setProperty("--bri", "0.04");
  }
  requestAnimationFrame(animatePreview);
}

const glowMaskUrl = new URL("./mascot/firefly-glow.webp", window.location.href).href;
els.firefly.style.setProperty("--glow-mask", `url("${glowMaskUrl}")`);

buildScenes();
buildSwatches();
buildModes();
buildTempos();
bindWheel();
bindUi();
render();
resetTelemetry();
setStatus("未连接");
requestAnimationFrame(animatePreview);
