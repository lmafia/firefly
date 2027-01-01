import { existsSync, readFileSync } from "node:fs";
import {
  CHAR_UUID,
  COMMAND_UUID,
  SERVICE_UUID,
  STATUS_FLAG_LOWBAT_WARN,
  STATUS_UUID,
  SYS_CMD_ISP,
  SYS_CMD_SHUTDOWN,
  SYS_CMD_STATUS,
  batteryLabel,
  FIREFLY_GLOW,
  breathLevel,
  decodePacket,
  fireflyLevel,
  isFireflyGlow,
  decodeStatus,
  encodeCommand,
  encodePacket,
} from "../src/protocol.js";

const board = readFileSync(new URL("../firmware/ch592d-v1/src/board.h", import.meta.url), "utf8");
const peripheral = readFileSync(new URL("../firmware/ch592d-v1/src/peripheral.c", import.meta.url), "utf8");
const profile = readFileSync(new URL("../firmware/ch592d-v1/src/rgb_profile.c", import.meta.url), "utf8");
const web = readFileSync(new URL("../src/ble.js", import.meta.url), "utf8");
const main = readFileSync(new URL("../firmware/ch592d-v1/src/main.c", import.meta.url), "utf8");
const makefile = readFileSync(new URL("../firmware/ch592d-v1/Makefile", import.meta.url), "utf8");
const wandProtocol = readFileSync(new URL("../wand-sticks3/include/firefly_protocol.h", import.meta.url), "utf8");
const wandBle = readFileSync(new URL("../wand-sticks3/src/firefly_ble.cpp", import.meta.url), "utf8");
const wandMain = readFileSync(new URL("../wand-sticks3/src/main.cpp", import.meta.url), "utf8");

function assert(cond, message) {
  if (!cond) {
    throw new Error(message);
  }
}

assert(SERVICE_UUID === "19b10000-e8f2-537e-4f6c-d104768a1214", "service uuid");
assert(CHAR_UUID === "19b10001-e8f2-537e-4f6c-d104768a1214", "char uuid");
assert(STATUS_UUID === "19b10002-e8f2-537e-4f6c-d104768a1214", "status uuid");
assert(COMMAND_UUID === "19b10003-e8f2-537e-4f6c-d104768a1214", "command uuid");
assert(STATUS_FLAG_LOWBAT_WARN === 0x40, "low battery warn flag");
assert(board.includes("RGB_PKT_LEN        8"), "packet length");
assert(board.includes("RGB_PKT_LEN_LEGACY 5"), "legacy packet length");
assert(board.includes('#define BLE_LOCAL_NAME     "Firefly"'), "device name");
assert(board.includes("#define FW_VERSION_MINOR   2"), "firmware 1.2.x");
assert(board.includes("#define FW_VERSION_PATCH   2"), "firmware 1.2.2");
assert(board.includes("#define FIREFLY_GLOW_R         190"), "firefly glow red");
assert(board.includes("#define FIREFLY_GLOW_G         255"), "firefly glow green");
assert(board.includes("#define FIREFLY_GLOW_B         28"), "firefly glow blue");
assert(peripheral.includes("fireflyEnvelope"), "firmware firefly envelope");
assert(wandMain.includes('"萤光"'), "wand default spell is firefly glow");
assert(wandMain.includes("g_gesture_mode"), "wand has gesture casting mode");
assert(wandMain.includes("kBtnBModeMs = 750"), "wand mode toggle hold");
assert(wandMain.includes("M5.Power.powerOff"), "wand idle power off");
assert(wandMain.includes("toggleLock"), "wand pocket lock");
assert(wandMain.includes("cycleTempo"), "wand breath tempo");
assert(wandMain.includes("updateShimmer"), "wand live shimmer");
assert(board.includes("#define STATUS_PKT_LEN     16"), "status packet length");
assert(board.includes("#define STATUS_FLAG_LOWBAT_WARN  0x40"), "firmware warn flag");
assert(peripheral.includes("'F', 'i', 'r', 'e', 'f', 'l', 'y'"), "scan response name");
assert(peripheral.includes("DEFAULT_ADVERTISING_INTERVAL         640"), "400 ms advertising");
assert(peripheral.includes("IDLE_SHUTDOWN_SEC           600"), "10 minute idle shutdown");
assert(peripheral.includes("BATTERY_LOW_MV              3050"), "critical shutdown threshold");
assert(peripheral.includes("BATTERY_WARN_MV             3180"), "early warning threshold");
assert(peripheral.includes("BATTERY_WARN_CLEAR_MV       3230"), "warning hysteresis");
assert(peripheral.includes("STATUS_FLAG_LOWBAT_WARN"), "firmware publishes warn flag");
assert(web.includes("namePrefix: DEVICE_NAME"), "web scans Firefly name prefix");
assert(profile.includes("RGB_PKT_LEN_LEGACY"), "firmware accepts legacy writes");
assert(profile.includes("rgbProfileStatusUUID"), "firmware exposes status characteristic");
assert(profile.includes("rgbProfileCommandUUID"), "firmware exposes command characteristic");
assert(web.includes("SERVICE_UUID") && web.includes("CHAR_UUID"), "web uses shared uuids");
assert(web.includes("STATUS_UUID") && web.includes("COMMAND_UUID"), "web uses status and command uuids");
assert(main.includes("EarlyBoot_HoldForIsp"), "early boot ISP hold");
assert(main.includes("Watchdog_Start"), "watchdog starts after init");
assert(makefile.includes("-DHAL_SLEEP=TRUE"), "HAL sleep enabled");
assert(wandProtocol.includes("FIREFLY_STATUS_FLAG_LOWBAT_WARN = 0x40"), "wand parses warn flag");
assert(wandProtocol.includes("FIREFLY_LOWBAT_WARN_MV = 3180"), "wand warn threshold");
assert(wandBle.includes("data[14]"), "wand reads status flags byte");
assert(wandMain.includes("status.low_battery_warn"), "wand highlights low battery warning");

const packet = encodePacket({
  mode: 2,
  r: 255,
  g: 180,
  b: 90,
  brightness: 180,
  breathPeriodDs: 28,
  breathStart: 10,
  breathEnd: 255,
});
assert(packet.length === 8, "encoded length");
assert([...packet].join(",") === "2,255,180,90,180,28,10,255", "encoded bytes");
const decoded = decodePacket(packet);
assert(decoded.mode === 2 && decoded.brightness === 180, "roundtrip");
assert(decoded.breathPeriodDs === 28 && decoded.breathStart === 10 && decoded.breathEnd === 255, "breath fields");

const legacy = decodePacket(Uint8Array.of(2, 160, 0, 255, 200));
assert(legacy.breathPeriodDs === 28 && legacy.breathStart === 10 && legacy.breathEnd === 255, "legacy decode defaults");
assert(breathLevel(0, 10, 255) === 10 && breathLevel(0.5, 10, 255) === 255, "breath rises to end");
assert(breathLevel(0, 200, 20) === 200 && breathLevel(0.5, 200, 20) === 20, "breath handles start above end");
assert(breathLevel(0.25, 0, 100) === 50, "breath midpoint");
assert(isFireflyGlow(FIREFLY_GLOW.r, FIREFLY_GLOW.g, FIREFLY_GLOW.b), "firefly glow color");
assert(fireflyLevel(0, 4, 255) === 4 && fireflyLevel(0.3, 4, 255) === 255, "firefly rise and linger");
assert(fireflyLevel(0.9, 4, 255) === 4, "firefly resting pause");

const command = encodeCommand(SYS_CMD_SHUTDOWN);
assert([...command].join(",") === "70,70,1", "shutdown command magic");
assert([...encodeCommand(SYS_CMD_ISP)].join(",") === "70,70,2", "isp command magic");
assert([...encodeCommand(SYS_CMD_STATUS)].join(",") === "70,70,3", "status command magic");

const statusBytes = Uint8Array.of(1, 1, 2, 2, 0xE4, 0x0C, 0, 5, 0x2C, 0x01, 0, 0, 0x58, 0x02, 0x23, 0);
const status = decodeStatus(statusBytes);
assert(status.version === "1.2.2", "status firmware version");
assert(status.vddMv === 3300, "status voltage little endian");
assert(status.uptimeSec === 300, "status uptime little endian");
assert(status.idleLeftSec === 600, "status idle countdown");
assert(status.resetReason === 5, "status reset reason");
assert(status.lowBatteryWarn === false, "status warn flag clear");

const warnBytes = Uint8Array.of(1, 1, 2, 2, 0x6C, 0x0C, 1, 5, 0x2C, 0x01, 0, 0, 0x58, 0x02, 0x63, 0);
const warn = decodeStatus(warnBytes);
assert(warn.vddMv === 3180, "warn voltage");
assert(warn.lowBatteryWarn === true, "status warn flag set");
assert(batteryLabel(warn.battery, warn.lowBatteryWarn) === "Charge", "warn label");

const buildBin = new URL("../firmware/ch592d-v1/build/firefly.bin", import.meta.url);
const shippedBin = new URL("../firmware/ch592d-v1/firefly.bin", import.meta.url);
const bin = readFileSync(existsSync(buildBin) ? buildBin : shippedBin);
const svc = Buffer.from("14128a7604d16c4f7e53f2e80000b119", "hex");
const chr = Buffer.from("14128a7604d16c4f7e53f2e80100b119", "hex");
const statusUuid = Buffer.from("14128a7604d16c4f7e53f2e80200b119", "hex");
const commandUuid = Buffer.from("14128a7604d16c4f7e53f2e80300b119", "hex");
assert(bin.includes(svc), "firmware binary contains service uuid");
assert(bin.includes(chr), "firmware binary contains characteristic uuid");
assert(bin.includes(statusUuid), "firmware binary contains status uuid");
assert(bin.includes(commandUuid), "firmware binary contains command uuid");
assert(bin.includes(Buffer.from("Firefly")), "firmware binary contains local name");

console.log("protocol check passed");
console.log(`service ${SERVICE_UUID}`);
console.log(`char    ${CHAR_UUID}`);
console.log(`status  ${STATUS_UUID}`);
console.log(`command ${COMMAND_UUID}`);
console.log("packet  [mode, r, g, b, brightness, breath_period_ds, breath_start, breath_end]");
