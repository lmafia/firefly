import { readFileSync } from "node:fs";
import {
  CHAR_UUID,
  COMMAND_UUID,
  SERVICE_UUID,
  STATUS_UUID,
  SYS_CMD_ISP,
  SYS_CMD_SHUTDOWN,
  SYS_CMD_STATUS,
  breathLevel,
  decodePacket,
  decodeStatus,
  encodeCommand,
  encodePacket,
} from "../src/protocol.js";

const board = readFileSync(new URL("../firmware/src/board.h", import.meta.url), "utf8");
const peripheral = readFileSync(new URL("../firmware/src/peripheral.c", import.meta.url), "utf8");
const profile = readFileSync(new URL("../firmware/src/rgb_profile.c", import.meta.url), "utf8");
const web = readFileSync(new URL("../src/ble.js", import.meta.url), "utf8");
const main = readFileSync(new URL("../firmware/src/main.c", import.meta.url), "utf8");
const makefile = readFileSync(new URL("../firmware/Makefile", import.meta.url), "utf8");

function assert(cond, message) {
  if (!cond) {
    throw new Error(message);
  }
}

assert(SERVICE_UUID === "19b10000-e8f2-537e-4f6c-d104768a1214", "service uuid");
assert(CHAR_UUID === "19b10001-e8f2-537e-4f6c-d104768a1214", "char uuid");
assert(STATUS_UUID === "19b10002-e8f2-537e-4f6c-d104768a1214", "status uuid");
assert(COMMAND_UUID === "19b10003-e8f2-537e-4f6c-d104768a1214", "command uuid");
assert(board.includes("RGB_PKT_LEN        8"), "packet length");
assert(board.includes("RGB_PKT_LEN_LEGACY 5"), "legacy packet length");
assert(board.includes('#define BLE_LOCAL_NAME     "Firefly"'), "device name");
assert(board.includes("#define FW_VERSION_MINOR   2"), "firmware 1.2.x");
assert(board.includes("#define STATUS_PKT_LEN     16"), "status packet length");
assert(peripheral.includes("'F', 'i', 'r', 'e', 'f', 'l', 'y'"), "scan response name");
assert(peripheral.includes("DEFAULT_ADVERTISING_INTERVAL         640"), "400 ms advertising");
assert(peripheral.includes("IDLE_SHUTDOWN_SEC           600"), "10 minute idle shutdown");
assert(web.includes("namePrefix: DEVICE_NAME"), "web scans Firefly name prefix");
assert(profile.includes("RGB_PKT_LEN_LEGACY"), "firmware accepts legacy writes");
assert(profile.includes("rgbProfileStatusUUID"), "firmware exposes status characteristic");
assert(profile.includes("rgbProfileCommandUUID"), "firmware exposes command characteristic");
assert(web.includes("SERVICE_UUID") && web.includes("CHAR_UUID"), "web uses shared uuids");
assert(web.includes("STATUS_UUID") && web.includes("COMMAND_UUID"), "web uses status and command uuids");
assert(main.includes("EarlyBoot_HoldForIsp"), "early boot ISP hold");
assert(main.includes("Watchdog_Start"), "watchdog starts after init");
assert(makefile.includes("-DHAL_SLEEP=TRUE"), "HAL sleep enabled");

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

const command = encodeCommand(SYS_CMD_SHUTDOWN);
assert([...command].join(",") === "70,70,1", "shutdown command magic");
assert([...encodeCommand(SYS_CMD_ISP)].join(",") === "70,70,2", "isp command magic");
assert([...encodeCommand(SYS_CMD_STATUS)].join(",") === "70,70,3", "status command magic");

const statusBytes = Uint8Array.of(1, 1, 2, 0, 0xE4, 0x0C, 0, 5, 0x2C, 0x01, 0, 0, 0x58, 0x02, 0x23, 0);
const status = decodeStatus(statusBytes);
assert(status.version === "1.2.0", "status firmware version");
assert(status.vddMv === 3300, "status voltage little endian");
assert(status.uptimeSec === 300, "status uptime little endian");
assert(status.idleLeftSec === 600, "status idle countdown");
assert(status.resetReason === 5, "status reset reason");

const bin = readFileSync(new URL("../firmware/build/firefly.bin", import.meta.url));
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
