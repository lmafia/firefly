#include <M5Unified.h>
#include <math.h>
#include <string.h>

#include "firefly_ble.h"
#include "firefly_protocol.h"
#include "gesture.h"
#include "pixel_fire.h"
#include "wand_audio.h"

namespace {

constexpr uint8_t kSpellCount = 7;
constexpr uint32_t kBtnBHoldMs = 350;
constexpr uint32_t kBtnBModeMs = 750;
constexpr uint32_t kGestureCooldownMs = 700;
constexpr uint32_t kPostCastLockMs = 1200;
constexpr float kCastMinBrightnessPct = 12.0f;
constexpr float kCastGyroDps = 210.0f;
constexpr float kCastAccelG = 0.42f;
constexpr float kDownGyroDps = 300.0f;
constexpr float kDownAccelG = 0.70f;

struct Spell {
  const char *name;
  uint8_t mode;
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t period_ds;
  uint16_t color;
};

const Spell kSpells[kSpellCount] = {
    {"萤光", FIREFLY_MODE_BREATH, 190, 255, 28, 36, 0xBFE3},
    {"暖金", FIREFLY_MODE_BREATH, 255, 180, 90, 32, 0xFDAA},
    {"冰蓝", FIREFLY_MODE_BREATH, 64, 196, 255, 26, 0x461F},
    {"烈红", FIREFLY_MODE_BREATH, 255, 24, 36, 22, 0xF8C4},
    {"翠绿", FIREFLY_MODE_BREATH, 72, 230, 176, 30, 0x4F76},
    {"彩虹", FIREFLY_MODE_RAINBOW, 255, 80, 180, 28, 0xFBF6},
    {"深睡", FIREFLY_MODE_OFF, 40, 40, 48, 28, 0x8410},
};

M5Canvas g_canvas(&M5.Display);

uint8_t g_spell = 0;
uint8_t g_brightness_pct = 78;
bool g_lit = false;
bool g_extinguished = false;
bool g_charging = false;
bool g_dissipating = false;
bool g_btn_a_holdoff = false;
bool g_cast_this_press = false;
bool g_adjusting = false;
float g_charge = 0.0f;
uint32_t g_btn_b_down_ms = 0;
bool g_btn_b_armed = false;
uint32_t g_cast_lock_until_ms = 0;
uint32_t g_last_gesture_ms = 0;
uint32_t g_cast_flash_until = 0;
uint32_t g_extinguish_until = 0;
int g_last_bright_step = -1;
bool g_gesture_mode = false;
bool g_mode_toggled = false;
bool g_drawing = false;
uint32_t g_last_imu_ms = 0;
uint32_t g_toast_until = 0;
const char *g_toast = "";
uint32_t g_miss_until = 0;
float g_gyro_bias_x = 0;
float g_gyro_bias_y = 0;
float g_last_gx = 0;
float g_last_gy = 0;

float g_grav_x = 0;
float g_grav_y = 0;
float g_grav_z = 1;
float g_prev_ax = 0;
float g_prev_ay = 0;
float g_prev_az = 1;

uint8_t pctToByte(uint8_t pct) {
  if (pct > 100) pct = 100;
  return (uint8_t)((pct * 255 + 50) / 100);
}

bool flamePrimed() {
  return g_charging || g_dissipating;
}

uint8_t castBrightnessPct() {
  float pct = kCastMinBrightnessPct + (100.0f - kCastMinBrightnessPct) * g_charge;
  if (pct < kCastMinBrightnessPct) pct = kCastMinBrightnessPct;
  if (pct > 100.0f) pct = 100.0f;
  return (uint8_t)(pct + 0.5f);
}

void fillControl(uint8_t packet[FIREFLY_PKT_LEN], uint8_t mode, uint8_t brightness_pct) {
  const Spell &spell = kSpells[g_spell];
  packet[0] = mode;
  packet[1] = spell.r;
  packet[2] = spell.g;
  packet[3] = spell.b;
  packet[4] = pctToByte(brightness_pct);
  packet[5] = spell.period_ds;
  packet[6] = 10;
  packet[7] = 255;
}

void sendSpell(uint8_t spell, uint8_t brightness_pct) {
  if (spell == 6) {
    fireflyBleSendShutdown();
    return;
  }
  const Spell &item = kSpells[spell];
  uint8_t packet[FIREFLY_PKT_LEN];
  packet[0] = item.mode;
  packet[1] = item.r;
  packet[2] = item.g;
  packet[3] = item.b;
  packet[4] = pctToByte(brightness_pct);
  packet[5] = item.period_ds;
  packet[6] = 10;
  packet[7] = 255;
  fireflyBleSendControl(packet);
}

void sendCurrentSpell(uint8_t brightness_pct) {
  sendSpell(g_spell, brightness_pct);
}

void sendOff() {
  uint8_t packet[FIREFLY_PKT_LEN];
  fillControl(packet, FIREFLY_MODE_OFF, g_brightness_pct);
  fireflyBleSendControl(packet);
}

void castSpell() {
  uint8_t bri = castBrightnessPct();
  uint32_t now = millis();
  g_charging = false;
  g_dissipating = false;
  g_btn_a_holdoff = M5.BtnA.isPressed();
  g_cast_this_press = true;
  g_charge = 0;
  g_last_gesture_ms = now;
  g_cast_lock_until_ms = now + kPostCastLockMs;
  g_cast_flash_until = now + 280;
  if (g_spell == 6) {
    g_lit = false;
    g_extinguished = true;
    g_extinguish_until = now + 700;
    pixelFireCast();
    pixelFireExtinguish();
    wandAudioSeal();
    fireflyBleSendShutdown();
    return;
  }
  g_lit = true;
  g_extinguished = false;
  g_brightness_pct = bri;
  pixelFireSetBlank(false);
  pixelFireCast();
  wandAudioCast();
  sendCurrentSpell(bri);
}

void beginDissipate() {
  g_charging = false;
  g_dissipating = true;
  wandAudioFizzle();
}

void extinguish() {
  g_lit = false;
  g_extinguished = true;
  g_charging = false;
  g_dissipating = false;
  g_charge = 0;
  g_extinguish_until = millis() + 700;
  g_last_gesture_ms = millis();
  pixelFireExtinguish();
  wandAudioExtinguish();
  sendOff();
}

void wakeFlame() {
  if (!g_extinguished) {
    return;
  }
  g_extinguished = false;
  pixelFireWake();
}

void cycleSpell() {
  g_spell = (uint8_t)((g_spell + 1) % kSpellCount);
  pixelFireSetSpell(g_spell);
  wandAudioSpell(g_spell);
}

float fireDrive() {
  float bright = g_brightness_pct / 100.0f;
  if (flamePrimed()) {
    float mixed = 0.30f + g_charge * 0.70f;
    if (g_charge >= 0.98f) {
      mixed = 1.0f;
    }
    return mixed;
  }
  if (g_lit) {
    return 0.24f + bright * 0.76f;
  }
  if (g_extinguished || millis() < g_extinguish_until) {
    return 0.0f;
  }
  return 0.68f;
}

float gyroMag(float gx, float gy, float gz) {
  return sqrtf(gx * gx + gy * gy + gz * gz);
}

void updateImu(float *roll_deg, bool *cast_flick, bool *down_flick) {
  *cast_flick = false;
  *down_flick = false;
  *roll_deg = 0;
  if (!M5.Imu.update()) {
    return;
  }
  float ax = 0, ay = 0, az = 0;
  float gx = 0, gy = 0, gz = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  M5.Imu.getGyro(&gx, &gy, &gz);
  g_last_gx = gx;
  g_last_gy = gy;
  if (!g_drawing && gyroMag(gx, gy, gz) < 18.0f) {
    g_gyro_bias_x = g_gyro_bias_x * 0.98f + gx * 0.02f;
    g_gyro_bias_y = g_gyro_bias_y * 0.98f + gy * 0.02f;
  }

  g_grav_x = g_grav_x * 0.90f + ax * 0.10f;
  g_grav_y = g_grav_y * 0.90f + ay * 0.10f;
  g_grav_z = g_grav_z * 0.90f + az * 0.10f;

  float dax = ax - g_prev_ax;
  float day = ay - g_prev_ay;
  float daz = az - g_prev_az;
  g_prev_ax = ax;
  g_prev_ay = ay;
  g_prev_az = az;
  float jerk = sqrtf(dax * dax + day * day + daz * daz);
  float spin = gyroMag(gx, gy, gz);

  // Portrait StickS3: roll around the long axis from the lateral accel pair.
  *roll_deg = atan2f(ax, az) * 57.2957795f;

  if (spin >= kCastGyroDps && jerk >= kCastAccelG) {
    *cast_flick = true;
  }

  uint32_t now = millis();
  if (now - g_last_gesture_ms < kGestureCooldownMs) {
    return;
  }

  // Downward flick: linear acceleration follows gravity, plus a sharp spin.
  float gnorm = sqrtf(g_grav_x * g_grav_x + g_grav_y * g_grav_y + g_grav_z * g_grav_z);
  if (gnorm > 0.4f) {
    float down = (dax * g_grav_x + day * g_grav_y + daz * g_grav_z) / gnorm;
    if (spin >= kDownGyroDps && down >= kDownAccelG) {
      *down_flick = true;
    }
  }
}

void drawPixelBar(int x, int y, int segments, int filled) {
  for (int i = 0; i < segments; i++) {
    uint8_t tone = (uint8_t)(12 + (i * 16) / (segments - 1));
    uint16_t color = (i < filled) ? pixelFireTone(tone) : pixelFireTone(5);
    g_canvas.fillRect(x + i * 10, y, 8, 4, color);
  }
}

void drawUi() {
  const Spell &spell = kSpells[g_spell];

  g_canvas.fillScreen(TFT_BLACK);
  g_canvas.fillRect(0, 0, 135, 20, 0x0841);

  FireflyLinkState link = fireflyBleState();
  FireflyStatus status = fireflyBleStatus();
  char line[20];
  if (status.valid) {
    snprintf(line, sizeof(line), "%u.%02uV", status.vdd_mv / 1000, (status.vdd_mv % 1000) / 10);
  } else {
    snprintf(line, sizeof(line), "--.-V");
  }
  bool low = status.valid && (status.low_battery_warn || status.battery >= 1 ||
                              status.vdd_mv < FIREFLY_LOWBAT_WARN_MV);
  int wand_pct = M5.Power.getBatteryLevel();
  if (wand_pct < 0) wand_pct = 0;
  if (wand_pct > 100) wand_pct = 100;

  pixelHudDraw(g_canvas, link == FIREFLY_CONNECTED, link == FIREFLY_CONNECTING, low, line, wand_pct,
               g_gesture_mode ? "符" : "灯");

  pixelFireDraw(g_canvas);
  if (g_drawing && gestureHasTrail()) {
    gestureDrawTrail(g_canvas, pixelFireTone(28));
  }
  int hud_top = pixelFireBottom();
  g_canvas.fillRect(0, hud_top, 135, 240 - hud_top, TFT_BLACK);

  if (g_adjusting) {
    g_canvas.fillRect(0, 20, 135, 22, TFT_BLACK);
    g_canvas.setFont(&fonts::efontCN_16);
    g_canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    g_canvas.setTextDatum(middle_center);
    snprintf(line, sizeof(line), "亮度 %u%%", g_brightness_pct);
    g_canvas.drawString(line, 67, 30);
    int filled = (g_brightness_pct - 10) * 10 / 90;
    drawPixelBar(18, 38, 10, filled);
  }

  if (millis() < g_toast_until) {
    g_canvas.setFont(&fonts::efontCN_16);
    g_canvas.setTextDatum(middle_center);
    g_canvas.setTextColor(0xFFE0, TFT_BLACK);
    g_canvas.drawString(g_toast, 67, 32);
  } else if (millis() < g_miss_until) {
    g_canvas.setFont(&fonts::efontCN_16);
    g_canvas.setTextDatum(middle_center);
    g_canvas.setTextColor(0x8410, TFT_BLACK);
    g_canvas.drawString("未识别", 67, 32);
  }

  g_canvas.setFont(&fonts::efontCN_16);
  g_canvas.setTextDatum(middle_center);
  if (g_extinguished) {
    g_canvas.setTextColor(0x4208, TFT_BLACK);
    g_canvas.drawString("已熄灭", 67, hud_top + 14);
    drawPixelBar(18, hud_top + 26, 10, 0);
  } else {
    g_canvas.setTextColor(pixelFireTone(26), TFT_BLACK);
    g_canvas.drawString(spell.name, 67, hud_top + 14);
    int filled = flamePrimed() ? (int)(g_charge * 10.0f + 0.5f)
                               : (g_brightness_pct * 10 + 50) / 100;
    drawPixelBar(18, hud_top + 26, 10, filled);
  }

  g_canvas.pushSprite(0, 0);
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.internal_mic = false;
  cfg.internal_spk = true;
  cfg.internal_imu = true;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.setBrightness(80);
  g_canvas.setPsram(true);
  g_canvas.setColorDepth(16);
  g_canvas.createSprite(M5.Display.width(), M5.Display.height());
  wandAudioBegin();
  fireflyBleBegin();
  pixelFireBegin();
  gestureBegin();
  pixelFireSetSpell(g_spell);
  g_last_imu_ms = millis();
}

void loop() {
  M5.update();
  wandAudioUpdate();

  if (fireflyBleTakeConnectedEvent()) {
    wandAudioConnected();
  }
  if (fireflyBleTakeDisconnectedEvent()) {
    wandAudioDisconnected();
  }

  float roll = 0;
  bool cast_flick = false;
  bool down_flick = false;
  updateImu(&roll, &cast_flick, &down_flick);

  uint32_t now = millis();

  if (M5.BtnB.wasPressed()) {
    g_btn_b_down_ms = now;
    g_btn_b_armed = true;
    wakeFlame();
  }
  if (g_btn_b_armed && M5.BtnB.isPressed() && (now - g_btn_b_down_ms) >= kBtnBModeMs && !g_mode_toggled) {
    g_gesture_mode = !g_gesture_mode;
    g_mode_toggled = true;
    g_adjusting = false;
    g_drawing = false;
    gestureReset();
    g_toast = g_gesture_mode ? "画符" : "切灯";
    g_toast_until = now + 900;
    wandAudioSpell(g_spell);
  }
  if (g_btn_b_armed && M5.BtnB.isPressed() && (now - g_btn_b_down_ms) >= kBtnBHoldMs &&
      (now - g_btn_b_down_ms) < kBtnBModeMs && !g_mode_toggled) {
    if (!g_adjusting) {
      g_adjusting = true;
      g_last_bright_step = g_brightness_pct;
    }
  }
  if (g_adjusting && M5.BtnB.isPressed()) {
    float clamped = roll;
    if (clamped < -70) clamped = -70;
    if (clamped > 70) clamped = 70;
    uint8_t pct = (uint8_t)(10 + (clamped + 70) * 90 / 140 + 0.5f);
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    if (abs((int)pct - g_last_bright_step) >= 5) {
      g_brightness_pct = pct;
      g_last_bright_step = pct;
      wandAudioBrightnessTick();
    } else {
      g_brightness_pct = pct;
    }
  }
  if (M5.BtnB.wasReleased()) {
    if (g_adjusting) {
      g_adjusting = false;
    } else if (!g_mode_toggled && g_btn_b_armed && (now - g_btn_b_down_ms) < kBtnBHoldMs &&
               !M5.BtnA.isPressed()) {
      cycleSpell();
    }
    g_btn_b_armed = false;
    g_mode_toggled = false;
  }

  if (g_btn_a_holdoff && !M5.BtnA.isPressed()) {
    g_btn_a_holdoff = false;
    g_cast_this_press = false;
  }

  if (g_gesture_mode) {
    if (M5.BtnA.isPressed() && !g_adjusting && !g_btn_a_holdoff) {
      wakeFlame();
      if (!g_drawing) {
        g_drawing = true;
        gestureReset();
      }
      float dt = (now - g_last_imu_ms) / 1000.0f;
      float yaw = g_last_gy - g_gyro_bias_y;
      float pitch = g_last_gx - g_gyro_bias_x;
      if (fabsf(yaw) < 4.0f) yaw = 0;
      if (fabsf(pitch) < 4.0f) pitch = 0;
      gestureAddSample(yaw, -pitch, dt);
      if (cast_flick && gesturePointCount() >= 8) {
        GestureId id = gestureRecognize();
        g_drawing = false;
        g_btn_a_holdoff = true;
        if (id == GESTURE_NONE) {
          g_miss_until = now + 700;
          wandAudioFizzle();
        } else if (id == GESTURE_DOWN) {
          extinguish();
        } else {
          uint8_t spell = 0;
          if (id == GESTURE_CROSS) spell = 1;
          else if (id == GESTURE_VEE) spell = 2;
          else if (id == GESTURE_CARET) spell = 3;
          else if (id == GESTURE_CIRCLE) spell = 5;
          g_spell = spell;
          pixelFireSetSpell(g_spell);
          g_charge = 1.0f;
          castSpell();
        }
        gestureReset();
      }
    } else if (M5.BtnA.wasReleased()) {
      if (g_drawing) {
        GestureId id = gestureRecognize();
        g_drawing = false;
        if (id == GESTURE_NONE) {
          g_miss_until = now + 700;
          wandAudioFizzle();
        } else if (id == GESTURE_DOWN) {
          extinguish();
        } else {
          uint8_t spell = 0;
          if (id == GESTURE_CROSS) spell = 1;
          else if (id == GESTURE_VEE) spell = 2;
          else if (id == GESTURE_CARET) spell = 3;
          else if (id == GESTURE_CIRCLE) spell = 5;
          g_spell = spell;
          pixelFireSetSpell(g_spell);
          g_charge = 1.0f;
          castSpell();
        }
        gestureReset();
      }
    }
  } else if (M5.BtnA.isPressed() && !g_adjusting && !g_btn_a_holdoff) {
    wakeFlame();
    if (!g_charging) {
      g_charging = true;
      g_dissipating = false;
      g_cast_this_press = false;
      g_charge = 0;
    }
    g_charge += 0.018f;
    if (g_charge > 1.0f) g_charge = 1.0f;
    wandAudioChargeTick(g_charge);
    if (cast_flick && !g_cast_this_press) {
      castSpell();
    }
  } else if (M5.BtnA.wasReleased()) {
    if (g_cast_this_press) {
      g_cast_this_press = false;
    } else if (g_charging) {
      beginDissipate();
    }
  }
  g_last_imu_ms = now;

  if (g_dissipating) {
    g_charge -= 0.035f;
    if (g_charge <= 0.0f) {
      g_charge = 0;
      g_dissipating = false;
    }
  }

  bool extinguish_locked = flamePrimed() || g_extinguished || now < g_cast_lock_until_ms;
  if (!M5.BtnA.isPressed() && !extinguish_locked && down_flick && g_lit) {
    extinguish();
  }

  pixelFireSetDrive(fireDrive(), flamePrimed(), g_charge, g_lit);
  pixelFireTick();
  drawUi();
  delay(8);
}
