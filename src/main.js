import { FireflyBle, bluetoothSupport } from "./ble.js";
import {
  FIREFLY_GLOW,
  FIREFLY_GLOW_DEFAULTS,
  SCENE_PRESETS,
  SYS_CMD_ISP,
  SYS_CMD_SHUTDOWN,
  SYS_CMD_STATUS,
  TEMPOS,
  breathLevel,
  clampBreathPeriod,
  clampByte,
  decodeStatus,
  fireflyLevel,
  gamma8,
  hsvToRgb,
  isFireflyGlow,
  rgbToHex,
  rgbToHsv,
} from "./protocol.js";

const state = {
  mode: 2,
  r: FIREFLY_GLOW.r,
  g: FIREFLY_GLOW.g,
  b: FIREFLY_GLOW.b,
  brightness: 179,
  breathPeriodDs: 22,
  breathStart: FIREFLY_GLOW_DEFAULTS.breathStart,
  breathEnd: FIREFLY_GLOW_DEFAULTS.breathEnd,
};

const els = {
  statusDot: document.getElementById("statusDot"),
  statusPill: document.getElementById("statusPill"),
  statusReadout: document.getElementById("statusReadout"),
  statusSheet: document.getElementById("statusSheet"),
  disconnectBtn: document.getElementById("disconnectBtn"),
  firefly: document.getElementById("firefly"),
  fireflyBody: document.getElementById("fireflyBody"),
  fireflyCanvas: document.getElementById("fireflyCanvas"),
  bgGlow: document.getElementById("bgGlow"),
  sparkles: document.getElementById("sparkles"),
  floorGlow: document.getElementById("floorGlow"),
  sliderBri: document.getElementById("sliderBri"),
  briLabel: document.getElementById("briLabel"),
  sliderHue: document.getElementById("sliderHue"),
  scenes: document.getElementById("scenes"),
  tempos: document.getElementById("tempos"),
  toast: document.getElementById("toast"),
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
let toastTimer = 0;
let lastVddText = "";
let batteryTone = "";

function showToast(text) {
  els.toast.hidden = false;
  els.toast.textContent = text;
  window.clearTimeout(toastTimer);
  toastTimer = window.setTimeout(() => {
    els.toast.hidden = true;
  }, 2200);
}

function closeSheet() {
  els.statusSheet.hidden = true;
  els.statusPill.setAttribute("aria-expanded", "false");
}

function setConnectedUi(connected) {
  els.statusDot.classList.toggle("on", connected && !batteryTone);
  els.refreshBtn.disabled = !connected;
  els.shutdownBtn.disabled = !connected;
  els.ispBtn.disabled = !connected;
  if (!connected) {
    els.statusReadout.textContent = "Connect";
    els.statusReadout.className = "status-readout tabular";
    els.statusDot.className = "dot";
    lastVddText = "";
    batteryTone = "";
    closeSheet();
  } else if (lastVddText) {
    els.statusReadout.textContent = lastVddText;
  } else {
    els.statusReadout.textContent = "Connected";
  }
}

function setStatus(text) {
  setConnectedUi(ble.connected);
  if (!ble.connected && /Scanning|Connecting|Reading/.test(text)) {
    els.statusReadout.textContent = "Connecting...";
  }
  if (text.includes("Synced")) showToast("Synced");
  else if (text.includes("Scanning")) showToast("Scanning...");
  else if (text.includes("Connecting")) showToast("Connecting...");
  else if (text.includes("Reading device status")) showToast("Reading status...");
  else if (text && text !== "Disconnected") showToast(text);
}

function resetTelemetry() {
  lastVddText = "";
  batteryTone = "";
  setConnectedUi(false);
}

function applyTelemetry(status) {
  const warn = status.lowBatteryWarn || status.battery === 1;
  const critical = status.battery === 2;
  batteryTone = critical ? "bad" : warn ? "warn" : "";
  lastVddText = `${(status.vddMv / 1000).toFixed(2)} V`;
  els.statusReadout.textContent = lastVddText;
  els.statusReadout.className = `status-readout tabular${batteryTone ? ` ${batteryTone}` : ""}`;
  els.statusDot.className = `dot on${batteryTone ? ` ${batteryTone}` : ""}`;
}

function brightnessPercent(value = state.brightness) {
  return Math.round((value / 255) * 100);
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
  const pct = brightnessPercent();
  const hsv = rgbToHsv(state.r, state.g, state.b);
  els.sliderBri.value = String(pct);
  els.briLabel.textContent = `${pct}%`;
  els.sliderHue.value = String(Math.round(hsv.h));
  setGlowColor(state.r, state.g, state.b);
  els.firefly.dataset.mode = String(state.mode);
  mascotView.mode = state.mode;
  if (state.mode !== 2 && state.mode !== 3 && state.mode !== 4) {
    const rest = state.mode === 0 ? 0.04 : Math.max(0.16, state.brightness / 255);
    setBri(rest);
  }
  document.documentElement.style.setProperty("--glow-a", state.mode === 0 ? "0.06" : "0.26");
  document.querySelectorAll(".scene").forEach((btn) => {
    const scene = SCENE_PRESETS.find((item) => item.name === btn.dataset.scene);
    btn.classList.toggle("active", Boolean(scene && sceneIsActive(scene)));
  });
  document.querySelectorAll(".tempo-btn").forEach((btn) => {
    btn.classList.toggle("active", Number(btn.dataset.period) === state.breathPeriodDs);
  });
  fillSlider(els.sliderBri, 0, 100);
}

function send(immediate = false) {
  if (applyingRemote) return;
  ble.queueState({ ...state }, { immediate });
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
  render();
  applyingRemote = false;
}

function setRgb(r, g, b, { keepMode = true } = {}) {
  state.r = clampByte(r);
  state.g = clampByte(g);
  state.b = clampByte(b);
  if (!keepMode && (state.mode === 0 || state.mode === 3)) state.mode = 2;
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
    state.breathStart = clampByte(scene.breathStart);
    state.breathEnd = clampByte(scene.breathEnd);
  }
  render();
  send(true);
}

function buildScenes() {
  els.scenes.innerHTML = "";
  SCENE_PRESETS.forEach((scene) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "scene";
    btn.dataset.scene = scene.name;
    const hex = rgbToHex(scene.r, scene.g, scene.b);
    const orbClass = scene.mode === 0 ? "orb off" : scene.mode === 3 ? "orb rainbow" : "orb";
    const orbRgb = scene.mode === 3 ? "255, 178, 74" : `${scene.r}, ${scene.g}, ${scene.b}`;
    const swatch = scene.mode === 0 ? "" : `style="color:${hex};--orb-rgb:${orbRgb}"`;
    btn.innerHTML = `<span class="${orbClass}" ${swatch}><i></i></span><span>${scene.name}</span>`;
    btn.addEventListener("click", () => applyScene(scene));
    els.scenes.appendChild(btn);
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

function buildSparkles() {
  const spots = [
    [16, 46, 3.0, 0.78],
    [24, 68, 3.6, 0.9],
    [38, 18, 2.4, 0.6],
    [70, 24, 3.2, 0.84],
    [86, 42, 3.8, 0.94],
    [90, 62, 2.6, 0.64],
    [76, 80, 3.0, 0.76],
    [20, 78, 2.4, 0.54],
  ];
  els.sparkles.innerHTML = spots.map(([x, y, size, alpha], i) => (
    `<i class="spark" style="left:${x}%;top:${y}%;--size:${size}px;--dur:${4.8 + (i % 4) * 0.7}s;--delay:${i * 0.28}s;--spark-a:${alpha}"></i>`
  )).join("");
}

function bindConfirm(btn, idleLabel, confirmLabel, action) {
  const label = btn.querySelector("span");
  let timer = 0;
  const reset = () => {
    btn.dataset.armed = "0";
    label.textContent = idleLabel;
    btn.classList.remove("armed");
  };
  btn.addEventListener("click", async () => {
    if (btn.disabled) return;
    if (btn.dataset.armed !== "1") {
      btn.dataset.armed = "1";
      label.textContent = confirmLabel;
      btn.classList.add("armed");
      window.clearTimeout(timer);
      timer = window.setTimeout(reset, 3000);
      return;
    }
    window.clearTimeout(timer);
    reset();
    await action();
  });
}

async function connectDevice() {
  try {
    await ble.connect();
    setStatus(`Synced, connected to ${ble.device?.name || "Firefly"}`);
    try {
      await ble.sendCommand(SYS_CMD_STATUS);
    } catch {
      // Older firmware can still control the LED without the status command.
    }
  } catch (error) {
    if (error?.name === "NotFoundError") {
      setStatus("Device selection cancelled");
    } else {
      setStatus(error.message || "Connection failed");
    }
    const supportNow = bluetoothSupport();
    if (!supportNow.ok) showToast(supportNow.reason);
  }
}

function bindUi() {
  els.statusPill.addEventListener("click", async () => {
    if (!ble.connected) {
      await connectDevice();
      return;
    }
    const open = els.statusSheet.hidden;
    els.statusSheet.hidden = !open;
    els.statusPill.setAttribute("aria-expanded", String(open));
  });

  document.addEventListener("click", (event) => {
    if (!els.statusSheet.hidden && !els.statusPill.contains(event.target) && !els.statusSheet.contains(event.target)) {
      closeSheet();
    }
  });

  els.disconnectBtn.addEventListener("click", async () => {
    closeSheet();
    await ble.disconnect();
    resetTelemetry();
    setStatus("Disconnected");
  });

  els.refreshBtn.addEventListener("click", async () => {
    closeSheet();
    try {
      showToast("Refreshing status...");
      await ble.sendCommand(SYS_CMD_STATUS);
      if (ble.statusCharacteristic) {
        const statusValue = await ble.statusCharacteristic.readValue();
        const status = decodeStatus(statusValue);
        if (status) applyTelemetry(status);
      }
      showToast("Status refreshed");
    } catch (error) {
      showToast(error.message || "Refresh failed");
    }
  });

  bindConfirm(els.shutdownBtn, "Deep Sleep", "Confirm", async () => {
    try {
      showToast("Entering deep sleep...");
      await ble.sendCommand(SYS_CMD_SHUTDOWN);
    } catch (error) {
      showToast(error.message || "Shutdown command failed");
    }
  });

  bindConfirm(els.ispBtn, "USB Flash", "Confirm", async () => {
    try {
      showToast("Entering USB flash mode...");
      await ble.sendCommand(SYS_CMD_ISP);
    } catch (error) {
      showToast(error.message || "Flash command failed");
    }
  });

  els.sliderBri.addEventListener("input", () => {
    state.brightness = clampByte((Number(els.sliderBri.value) / 100) * 255);
    render();
    send();
  });
  els.sliderBri.addEventListener("change", () => send(true));

  els.sliderHue.addEventListener("input", () => {
    const rgb = hsvToRgb(Number(els.sliderHue.value), 0.86, 1);
    setRgb(rgb.r, rgb.g, rgb.b, { keepMode: false });
  });
  els.sliderHue.addEventListener("change", () => send(true));
}

function setGlowColor(r, g, b) {
  const hex = rgbToHex(r, g, b);
  const rgb = `${r}, ${g}, ${b}`;
  els.firefly.style.setProperty("--orb", rgb);
  mascotView.rgb = { r, g, b };
  document.documentElement.style.setProperty("--glow", hex);
  document.documentElement.style.setProperty("--glow-rgb", rgb);
  const pale = isFireflyGlow(r, g, b)
    ? [232, 244, 123]
    : [r, g, b].map((channel) => Math.round(channel * 0.5 + 255 * 0.5));
  document.documentElement.style.setProperty("--track-rgb", pale.join(", "));
  const floor = isFireflyGlow(r, g, b) ? [255, 226, 96] : [r, g, b];
  document.documentElement.style.setProperty("--floor-rgb", floor.join(", "));
  const nativeGlow = isFireflyGlow(r, g, b) || state.mode === 0;
  els.firefly.style.setProperty("--recolor", nativeGlow ? "0" : "1");
  mascotView.recolor = nativeGlow ? 0 : 1;
  els.bgGlow.style.setProperty("--glow-rgb", rgb);
}

function setBri(value) {
  mascotView.bri = value;
  els.firefly.style.setProperty("--bri", String(value));
  els.floorGlow.style.setProperty("--bri", String(value));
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
    setBri(Math.max(0.05, bri));
    document.documentElement.style.setProperty("--glow-a", String(0.08 + bri * 0.26));
  } else if (state.mode === 3) {
    const hue = reduceMotion ? 0 : (now / 28) % 360;
    const rgb = hsvToRgb(hue, 0.72, 1);
    setGlowColor(rgb.r, rgb.g, rgb.b);
    const shimmer = reduceMotion ? 0.78 : 0.55 + 0.25 * (0.5 + 0.5 * Math.sin(now / 420));
    setBri(Math.max(0.12, shimmer * briScale));
    document.documentElement.style.setProperty("--glow-a", String(0.14 + shimmer * 0.16));
  } else if (state.mode === 4) {
    const on = reduceMotion ? true : Math.floor(now / 360) % 2 === 0;
    setBri(on ? Math.max(0.16, briScale) : 0.05);
  } else if (state.mode === 1) {
    setBri(Math.max(0.16, briScale));
  } else {
    setBri(0.04);
  }
  requestAnimationFrame(animatePreview);
}

const mascotBase = new URL("./mascot/", window.location.href);
const glowMaskUrl = new URL(reduceMotion ? "firefly-glow-still.webp" : "firefly-glow.webp", mascotBase).href;
els.firefly.style.setProperty("--glow-mask", `url("${glowMaskUrl}")`);
if (reduceMotion && els.fireflyBody) {
  els.fireflyBody.src = new URL("firefly-body.webp", mascotBase).href;
}

const mascotView = {
  body: [],
  glow: [],
  ready: false,
  startedAt: 0,
  rgb: { r: state.r, g: state.g, b: state.b },
  bri: 0.7,
  recolor: 0,
  mode: state.mode,
};

function mascotFrameIndex(now) {
  if (reduceMotion || mascotView.body.length <= 1) return 0;
  return Math.floor((now - mascotView.startedAt) / 140) % mascotView.body.length;
}

function drawMascot(now) {
  if (!mascotView.ready || !els.fireflyCanvas) return;
  const canvas = els.fireflyCanvas;
  const css = canvas.clientWidth || 1;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const pixel = Math.max(1, Math.round(css * dpr));
  if (canvas.width !== pixel || canvas.height !== pixel) {
    canvas.width = pixel;
    canvas.height = pixel;
  }
  const ctx = canvas.getContext("2d");
  const index = mascotFrameIndex(now);
  const body = mascotView.body[index];
  const glow = mascotView.glow[Math.min(index, mascotView.glow.length - 1)];
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.clearRect(0, 0, pixel, pixel);
  ctx.drawImage(body, 0, 0, pixel, pixel);

  const tint = document.createElement("canvas");
  tint.width = pixel;
  tint.height = pixel;
  const tintCtx = tint.getContext("2d");
  tintCtx.drawImage(glow, 0, 0, pixel, pixel);
  tintCtx.globalCompositeOperation = "source-in";
  tintCtx.fillStyle = `rgb(${mascotView.rgb.r}, ${mascotView.rgb.g}, ${mascotView.rgb.b})`;
  tintCtx.fillRect(0, 0, pixel, pixel);

  const bri = mascotView.bri;
  const recolor = mascotView.mode === 0 ? 0 : mascotView.recolor;
  ctx.save();
  if (recolor > 0.01) {
    ctx.globalCompositeOperation = "color";
    ctx.globalAlpha = Math.min(1, 0.55 + bri * 0.45) * recolor;
    ctx.drawImage(tint, 0, 0);
    ctx.globalCompositeOperation = "source-over";
    ctx.globalAlpha = Math.min(0.62, 0.28 + bri * 0.34) * recolor;
    ctx.drawImage(tint, 0, 0);
    ctx.globalCompositeOperation = "screen";
    ctx.filter = `blur(${Math.max(4, pixel * 0.024)}px)`;
    ctx.globalAlpha = Math.max(0.08, bri * 0.42) * recolor;
    ctx.drawImage(tint, 0, 0);
    ctx.filter = "none";
  }

  const dim = mascotView.mode === 0 ? 0.97 : Math.max(0, (0.62 - bri) * 0.7);
  if (dim > 0.02) {
    tintCtx.globalCompositeOperation = "source-in";
    tintCtx.fillStyle = "#03060b";
    tintCtx.fillRect(0, 0, pixel, pixel);
    ctx.filter = "none";
    ctx.globalCompositeOperation = "source-over";
    ctx.globalAlpha = Math.min(0.98, dim);
    ctx.drawImage(tint, 0, 0);
    if (mascotView.mode === 0) {
      ctx.filter = `blur(${Math.max(3, pixel * 0.018)}px)`;
      ctx.globalAlpha = 0.72;
      ctx.drawImage(tint, 0, 0);
      ctx.filter = "none";
    }
  }
  ctx.restore();
}

function canDecodeMascotFrames() {
  return typeof ImageDecoder === "function";
}

async function decodeMascotFrames(url) {
  const response = await fetch(url);
  if (!response.ok) throw new Error(`mascot ${response.status}`);
  const data = await response.arrayBuffer();
  // createImageBitmap() only returns the first frame of an animated WebP.
  // Without ImageDecoder, keep the looping <img> instead of a still canvas.
  if (!canDecodeMascotFrames()) return [];
  const decoder = new ImageDecoder({ data, type: "image/webp" });
  await decoder.tracks.ready;
  const count = reduceMotion ? 1 : decoder.tracks.selectedTrack.frameCount;
  const frames = [];
  for (let index = 0; index < count; index += 1) {
    const { image } = await decoder.decode({ frameIndex: index });
    frames.push(await createImageBitmap(image));
    image.close();
  }
  decoder.close();
  return frames;
}

function mascotCanvasReady(body, glow) {
  if (body.length === 0 || glow.length === 0) return false;
  if (reduceMotion) return true;
  return body.length > 1 && glow.length > 1;
}

async function startMascotCanvas() {
  if (!els.fireflyCanvas) return;
  if (!canDecodeMascotFrames()) return;
  const bodyUrl = new URL(reduceMotion ? "firefly-body.webp" : "firefly-animated.webp", mascotBase).href;
  const glowUrl = new URL(reduceMotion ? "firefly-glow-still.webp" : "firefly-glow.webp", mascotBase).href;
  try {
    const [body, glow] = await Promise.all([decodeMascotFrames(bodyUrl), decodeMascotFrames(glowUrl)]);
    mascotView.body = body;
    mascotView.glow = glow;
    mascotView.ready = mascotCanvasReady(body, glow);
    mascotView.startedAt = performance.now();
    if (mascotView.ready) {
      els.firefly.classList.add("canvas-ready");
      drawMascot(mascotView.startedAt);
    }
  } catch (error) {
    mascotView.ready = false;
  }
}

function tickMascot(now) {
  drawMascot(now);
  if (!reduceMotion) requestAnimationFrame(tickMascot);
}

startMascotCanvas().then(() => {
  if (mascotView.ready) requestAnimationFrame(tickMascot);
});

buildScenes();
buildTempos();
buildSparkles();
bindUi();
render();
resetTelemetry();
setStatus("");
requestAnimationFrame(animatePreview);
