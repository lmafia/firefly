export const DEVICE_NAME = "Firefly";
export const SERVICE_UUID = "19b10000-e8f2-537e-4f6c-d104768a1214";
export const CHAR_UUID = "19b10001-e8f2-537e-4f6c-d104768a1214";
export const STATUS_UUID = "19b10002-e8f2-537e-4f6c-d104768a1214";
export const COMMAND_UUID = "19b10003-e8f2-537e-4f6c-d104768a1214";
export const STATUS_PKT_LEN = 16;
export const SYS_CMD_SHUTDOWN = 0x01;
export const SYS_CMD_ISP = 0x02;
export const SYS_CMD_STATUS = 0x03;
export const STATUS_FLAG_LOWBAT_WARN = 0x40;

export const MODES = [
  { id: 0, key: "off", label: "Off" },
  { id: 1, key: "solid", label: "Solid" },
  { id: 2, key: "breath", label: "Breath" },
  { id: 3, key: "rainbow", label: "Rainbow" },
  { id: 4, key: "strobe", label: "Strobe" },
];

export const FIREFLY_GLOW = { r: 190, g: 255, b: 28 };

export const PRESETS = [
  { name: "Firefly", r: FIREFLY_GLOW.r, g: FIREFLY_GLOW.g, b: FIREFLY_GLOW.b },
  { name: "Gold", r: 255, g: 180, b: 90 },
  { name: "Red", r: 255, g: 24, b: 36 },
  { name: "Ice", r: 64, g: 196, b: 255 },
  { name: "Pink", r: 255, g: 122, b: 168 },
  { name: "Mint", r: 72, g: 230, b: 176 },
  { name: "Purple", r: 168, g: 92, b: 255 },
];

export const BREATH_PERIOD_MIN = 5;
export const BREATH_PERIOD_MAX = 100;
export const BREATH_DEFAULTS = {
  breathPeriodDs: 28,
  breathStart: 10,
  breathEnd: 255,
};

export const FIREFLY_GLOW_DEFAULTS = {
  breathPeriodDs: 36,
  breathStart: 4,
  breathEnd: 255,
};

/** Scene chips aligned with the StickS3 wand spells. */
export const SCENE_PRESETS = [
  {
    name: "Firefly",
    mode: 2,
    r: FIREFLY_GLOW.r,
    g: FIREFLY_GLOW.g,
    b: FIREFLY_GLOW.b,
    breathPeriodDs: FIREFLY_GLOW_DEFAULTS.breathPeriodDs,
    breathStart: FIREFLY_GLOW_DEFAULTS.breathStart,
    breathEnd: FIREFLY_GLOW_DEFAULTS.breathEnd,
  },
  { name: "Gold", mode: 2, r: 255, g: 180, b: 90, breathPeriodDs: 32, breathStart: 10, breathEnd: 255 },
  { name: "Ice", mode: 2, r: 64, g: 196, b: 255, breathPeriodDs: 26, breathStart: 10, breathEnd: 255 },
  { name: "Red", mode: 2, r: 255, g: 24, b: 36, breathPeriodDs: 22, breathStart: 10, breathEnd: 255 },
  { name: "Mint", mode: 2, r: 72, g: 230, b: 176, breathPeriodDs: 30, breathStart: 10, breathEnd: 255 },
  { name: "Rainbow", mode: 3, r: 255, g: 80, b: 180, breathPeriodDs: 28, breathStart: 10, breathEnd: 255 },
  { name: "Off", mode: 0, r: 40, g: 40, b: 48, breathPeriodDs: 28, breathStart: 10, breathEnd: 255 },
];

/** Breath tempo pills matching the StickS3 wand: Slow 4.0 s / Med 2.2 s / Fast 0.8 s. */
export const TEMPOS = [
  { name: "Slow", periodDs: 40 },
  { name: "Med", periodDs: 22 },
  { name: "Fast", periodDs: 8 },
];

export function clampBreathPeriod(value) {
  const n = Number(value);
  if (!Number.isFinite(n)) return BREATH_DEFAULTS.breathPeriodDs;
  return Math.max(BREATH_PERIOD_MIN, Math.min(BREATH_PERIOD_MAX, Math.round(n)));
}

export function encodePacket({
  mode,
  r,
  g,
  b,
  brightness,
  breathPeriodDs = BREATH_DEFAULTS.breathPeriodDs,
  breathStart = BREATH_DEFAULTS.breathStart,
  breathEnd = BREATH_DEFAULTS.breathEnd,
}) {
  return Uint8Array.of(
    clampByte(mode),
    clampByte(r),
    clampByte(g),
    clampByte(b),
    clampByte(brightness),
    clampBreathPeriod(breathPeriodDs),
    clampByte(breathStart),
    clampByte(breathEnd),
  );
}

export function decodePacket(view) {
  const bytes = view instanceof DataView
    ? new Uint8Array(view.buffer, view.byteOffset, view.byteLength)
    : view;
  if (!bytes || bytes.length < 5) {
    return null;
  }
  return {
    mode: bytes[0],
    r: bytes[1],
    g: bytes[2],
    b: bytes[3],
    brightness: bytes[4],
    breathPeriodDs: bytes.length >= 8 ? clampBreathPeriod(bytes[5]) : BREATH_DEFAULTS.breathPeriodDs,
    breathStart: bytes.length >= 8 ? bytes[6] : BREATH_DEFAULTS.breathStart,
    breathEnd: bytes.length >= 8 ? bytes[7] : BREATH_DEFAULTS.breathEnd,
  };
}

export function breathLevel(phase01, start, end) {
  const t = ((phase01 % 1) + 1) % 1;
  const tri = t < 0.5 ? t * 2 : (1 - t) * 2;
  const level = start + (end - start) * tri;
  return Math.max(0, Math.min(255, level));
}

export function isFireflyGlow(r, g, b) {
  return r === FIREFLY_GLOW.r && g === FIREFLY_GLOW.g && b === FIREFLY_GLOW.b;
}

export function fireflyLevel(phase01, start, end) {
  const t = ((phase01 % 1) + 1) % 1;
  const rise = 0.18;
  const hold = 0.24;
  const fade = 0.36;
  let mix = 0;
  if (t < rise) {
    const u = t / rise;
    mix = 1 - (1 - u) * (1 - u);
  } else if (t < rise + hold) {
    mix = 1;
  } else if (t < rise + hold + fade) {
    const u = (t - rise - hold) / fade;
    mix = 1 - u * u;
  }
  return Math.max(0, Math.min(255, start + (end - start) * mix));
}

export function gamma8(value) {
  const v = Math.max(0, Math.min(255, value));
  return (v * v) / 255;
}

export function encodeCommand(opcode) {
  return Uint8Array.of(0x46, 0x46, opcode);
}

export function decodeStatus(view) {
  const bytes = view instanceof DataView
    ? new Uint8Array(view.buffer, view.byteOffset, view.byteLength)
    : view;
  if (!bytes || bytes.length < STATUS_PKT_LEN) {
    return null;
  }
  const uptime = bytes[8] | (bytes[9] << 8) | (bytes[10] << 16) | (bytes[11] << 24);
  return {
    proto: bytes[0],
    version: `${bytes[1]}.${bytes[2]}.${bytes[3]}`,
    vddMv: bytes[4] | (bytes[5] << 8),
    battery: bytes[6],
    resetReason: bytes[7],
    uptimeSec: uptime >>> 0,
    idleLeftSec: bytes[12] | (bytes[13] << 8),
    flags: bytes[14],
    lowBatteryWarn: Boolean(bytes[14] & STATUS_FLAG_LOWBAT_WARN),
  };
}

export function batteryLabel(code, lowBatteryWarn = false) {
  if (code === 2) return "Critical";
  if (code === 1 || lowBatteryWarn) return "Charge";
  return "OK";
}

export function resetReasonLabel(code) {
  switch (code) {
    case 0: return "Software reset";
    case 1: return "Power-on reset";
    case 2: return "Watchdog reset";
    case 3: return "External reset";
    case 5: return "Wake from shutdown";
    default: return "Wake reset";
  }
}

export function formatUptime(seconds) {
  const total = Math.max(0, Number(seconds) || 0);
  const h = Math.floor(total / 3600);
  const m = Math.floor((total % 3600) / 60);
  const s = total % 60;
  if (h > 0) return `${h}h ${m}m ${s}s`;
  if (m > 0) return `${m}m ${s}s`;
  return `${s}s`;
}

export function clampByte(value) {
  const n = Number(value);
  if (!Number.isFinite(n)) return 0;
  return Math.max(0, Math.min(255, Math.round(n)));
}

export function rgbToHex(r, g, b) {
  return `#${[r, g, b].map((v) => clampByte(v).toString(16).padStart(2, "0")).join("")}`;
}

export function hexToRgb(hex) {
  const raw = hex.replace("#", "");
  return {
    r: parseInt(raw.slice(0, 2), 16),
    g: parseInt(raw.slice(2, 4), 16),
    b: parseInt(raw.slice(4, 6), 16),
  };
}

export function hsvToRgb(h, s, v) {
  const hh = ((h % 360) + 360) % 360;
  const c = v * s;
  const x = c * (1 - Math.abs(((hh / 60) % 2) - 1));
  const m = v - c;
  let rp = 0;
  let gp = 0;
  let bp = 0;
  if (hh < 60) [rp, gp, bp] = [c, x, 0];
  else if (hh < 120) [rp, gp, bp] = [x, c, 0];
  else if (hh < 180) [rp, gp, bp] = [0, c, x];
  else if (hh < 240) [rp, gp, bp] = [0, x, c];
  else if (hh < 300) [rp, gp, bp] = [x, 0, c];
  else [rp, gp, bp] = [c, 0, x];
  return {
    r: Math.round((rp + m) * 255),
    g: Math.round((gp + m) * 255),
    b: Math.round((bp + m) * 255),
  };
}

export function rgbToHsv(r, g, b) {
  const rr = r / 255;
  const gg = g / 255;
  const bb = b / 255;
  const max = Math.max(rr, gg, bb);
  const min = Math.min(rr, gg, bb);
  const d = max - min;
  let h = 0;
  if (d !== 0) {
    if (max === rr) h = 60 * (((gg - bb) / d) % 6);
    else if (max === gg) h = 60 * ((bb - rr) / d + 2);
    else h = 60 * ((rr - gg) / d + 4);
  }
  if (h < 0) h += 360;
  return { h, s: max === 0 ? 0 : d / max, v: max };
}
