#include "pixel_fire.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr int kW = 45;
constexpr int kH = 62;
constexpr int kScale = 3;
constexpr int kOriginX = 0;
constexpr int kOriginY = 20;
constexpr int kFlameBottom = kOriginY + kH * kScale;
constexpr int kSparkMax = 40;
constexpr int kSmokeMax = 16;
constexpr int kScreenW = 135;

uint8_t g_heat[kW * kH];
uint8_t g_next[kW * kH];
uint16_t g_palette[7][32];
uint8_t g_spell = 0;
float g_intensity = 0.78f;
bool g_charging = false;
float g_charge = 0;
bool g_lit = false;
bool g_extinguishing = false;
bool g_blank = false;
int g_flame_h = 40;
int g_base_half = 12;
uint32_t g_extinguish_until = 0;
uint32_t g_cast_until = 0;
uint16_t g_rng = 0xACE1;

struct Particle {
  int16_t x;
  int16_t y;
  int8_t vx;
  int8_t vy;
  uint8_t life;
  uint8_t size;
  uint8_t gather;
  uint16_t color;
};

Particle g_sparks[kSparkMax];
Particle g_smoke[kSmokeMax];

uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

uint16_t rnd() {
  g_rng ^= (uint16_t)(g_rng << 7);
  g_rng ^= (uint16_t)(g_rng >> 9);
  g_rng ^= (uint16_t)(g_rng << 8);
  return g_rng;
}

void putStop(uint16_t *pal, int index, uint8_t r, uint8_t g, uint8_t b) {
  pal[index] = rgb565(r, g, b);
}

void lerpPalette(uint16_t *pal, const uint8_t stops[][4], int stop_count) {
  for (int i = 0; i < 32; i++) {
    int seg = 0;
    while (seg < stop_count - 2 && stops[seg + 1][0] < i) {
      seg++;
    }
    const uint8_t *a = stops[seg];
    const uint8_t *b = stops[seg + 1];
    int span = (int)b[0] - (int)a[0];
    int frac = span <= 0 ? 0 : (i - (int)a[0]);
    if (frac < 0) frac = 0;
    if (span > 0 && frac > span) frac = span;
    uint8_t r = span <= 0 ? b[1] : (uint8_t)(a[1] + ((int)b[1] - (int)a[1]) * frac / span);
    uint8_t g = span <= 0 ? b[2] : (uint8_t)(a[2] + ((int)b[2] - (int)a[2]) * frac / span);
    uint8_t bl = span <= 0 ? b[3] : (uint8_t)(a[3] + ((int)b[3] - (int)a[3]) * frac / span);
    putStop(pal, i, r, g, bl);
  }
  pal[0] = 0x0000;
}

void buildPalettes() {
  static const uint8_t glow[][4] = {
      {0, 0, 0, 0}, {6, 18, 24, 0}, {12, 52, 78, 4}, {18, 108, 150, 8},
      {24, 168, 214, 16}, {28, 214, 246, 30}, {31, 236, 255, 96},
  };
  static const uint8_t gold[][4] = {
      {0, 0, 0, 0}, {6, 28, 10, 0}, {12, 92, 36, 0}, {18, 168, 78, 8},
      {24, 230, 150, 28}, {28, 255, 206, 72}, {31, 255, 244, 196},
  };
  static const uint8_t ice[][4] = {
      {0, 0, 0, 0}, {6, 0, 8, 36}, {12, 0, 28, 84}, {18, 0, 78, 150},
      {24, 20, 150, 210}, {28, 120, 220, 245}, {31, 230, 250, 255},
  };
  static const uint8_t crimson[][4] = {
      {0, 0, 0, 0}, {6, 28, 0, 0}, {12, 92, 0, 4}, {18, 168, 12, 8},
      {24, 230, 36, 8}, {28, 255, 120, 16}, {31, 255, 236, 160},
  };
  static const uint8_t emerald[][4] = {
      {0, 0, 0, 0}, {6, 0, 18, 8}, {12, 0, 52, 22}, {18, 8, 110, 48},
      {24, 24, 180, 90}, {28, 90, 240, 150}, {31, 220, 255, 220},
  };
  static const uint8_t seal[][4] = {
      {0, 0, 0, 0}, {8, 8, 6, 12}, {16, 22, 14, 32}, {24, 48, 28, 68},
      {31, 86, 52, 110},
  };
  lerpPalette(g_palette[0], glow, 7);
  lerpPalette(g_palette[1], gold, 7);
  lerpPalette(g_palette[2], ice, 7);
  lerpPalette(g_palette[3], crimson, 7);
  lerpPalette(g_palette[4], emerald, 7);
  lerpPalette(g_palette[6], seal, 5);
}

void buildRainbow(uint8_t phase) {
  for (int i = 0; i < 32; i++) {
    if (i == 0) {
      g_palette[5][i] = 0;
      continue;
    }
    float hue = fmodf((float)phase * 2.4f + (float)i * 7.5f, 360.0f);
    float sat = 0.85f;
    float val = 0.18f + 0.82f * ((float)i / 31.0f);
    float c = val * sat;
    float x = c * (1.0f - fabsf(fmodf(hue / 60.0f, 2.0f) - 1.0f));
    float m = val - c;
    float r = 0, g = 0, b = 0;
    if (hue < 60) { r = c; g = x; }
    else if (hue < 120) { r = x; g = c; }
    else if (hue < 180) { g = c; b = x; }
    else if (hue < 240) { g = x; b = c; }
    else if (hue < 300) { r = x; b = c; }
    else { r = c; b = x; }
    g_palette[5][i] = rgb565((uint8_t)((r + m) * 255), (uint8_t)((g + m) * 255), (uint8_t)((b + m) * 255));
  }
}

uint16_t heatColor(uint8_t heat) {
  if (heat > 31) heat = 31;
  return g_palette[g_spell][heat];
}

float visualDrive() {
  if (g_extinguishing) {
    return 0.0f;
  }
  float drive = g_intensity;
  if (g_charging) {
    drive = 0.42f + g_charge * 0.58f;
  } else if (g_lit) {
    drive = g_intensity;
  } else {
    drive = 0.66f + 0.03f * sinf(millis() * 0.005f);
  }
  if (g_spell == 6) {
    drive *= 0.62f + 0.10f * sinf(millis() * 0.004f);
  }
  if (drive < 0) drive = 0;
  if (drive > 1) drive = 1;
  return drive;
}

void updateFlameShape(float drive) {
  float height = 0.34f + drive * 0.54f;
  float width = 0.46f + drive * 0.18f;
  if (g_charging) {
    height = 0.64f + g_charge * 0.24f;
    width = 0.56f + g_charge * 0.08f;
  }
  if (height > 0.90f) height = 0.90f;
  if (width > 0.64f) width = 0.64f;
  g_flame_h = (int)(height * kH + 0.5f);
  if (g_flame_h < 16) g_flame_h = 16;
  if (g_flame_h > kH - 2) g_flame_h = kH - 2;
  g_base_half = (int)(width * kW * 0.5f + 0.5f);
  if (g_base_half < 7) g_base_half = 7;
  if (g_base_half > 14) g_base_half = 14;
}

int taperHalf(int rise) {
  if (rise <= 0) return g_base_half;
  float t = (float)rise / (float)g_flame_h;
  if (t > 1.0f) t = 1.0f;
  float belly = 1.0f;
  if (t < 0.18f) {
    belly = 0.86f + t;
  }
  float taper = belly * (1.0f - 0.82f * t * t);
  int half = (int)(g_base_half * taper + 0.5f);
  if (half < 1) half = 1;
  return half;
}

int coreX() { return kScreenW / 2; }

int coreY() {
  return kFlameBottom - 18 - (int)(visualDrive() * 28);
}

void spawnSpark(int x, int y, int vx, int vy, uint16_t color, uint8_t size, uint8_t gather) {
  for (int i = 0; i < kSparkMax; i++) {
    if (g_sparks[i].life == 0) {
      g_sparks[i] = {(int16_t)x, (int16_t)y, (int8_t)vx, (int8_t)vy,
                     (uint8_t)(gather ? 28 : 16), size, gather, color};
      return;
    }
  }
}

void spawnSmoke(int x, int y) {
  for (int i = 0; i < kSmokeMax; i++) {
    if (g_smoke[i].life == 0) {
      uint8_t shade = (uint8_t)(70 + (rnd() % 50));
      g_smoke[i] = {(int16_t)x, (int16_t)y, (int8_t)((int)(rnd() % 3) - 1), -1, 22,
                    (uint8_t)(3 + (rnd() & 1) * 3), 0, rgb565(shade, shade, shade + 8)};
      return;
    }
  }
}

void stepParticles() {
  int cx = coreX();
  int cy = coreY();
  for (int i = 0; i < kSparkMax; i++) {
    Particle &p = g_sparks[i];
    if (p.life == 0) continue;
    if (p.gather) {
      if (p.x < cx - 2) p.vx = (int8_t)(1 + (rnd() & 1));
      else if (p.x > cx + 2) p.vx = (int8_t)(-1 - (int)(rnd() & 1));
      else p.vx = 0;
      if (p.y > cy) p.vy = (int8_t)(-1 - (int)(rnd() & 1));
      else p.vy = -1;
      int dx = p.x - cx;
      int dy = p.y - cy;
      if (dx < 0) dx = -dx;
      if (dy < 0) dy = -dy;
      if (dx + dy < 8) {
        p.life = 0;
        continue;
      }
    } else if ((rnd() & 3) == 0) {
      p.vy = (int8_t)(p.vy - 1);
    }
    p.x = (int16_t)(p.x + p.vx);
    p.y = (int16_t)(p.y + p.vy);
    p.life--;
  }
  for (int i = 0; i < kSmokeMax; i++) {
    if (g_smoke[i].life == 0) continue;
    g_smoke[i].x = (int16_t)(g_smoke[i].x + g_smoke[i].vx);
    g_smoke[i].y = (int16_t)(g_smoke[i].y + g_smoke[i].vy);
    g_smoke[i].life--;
  }
}

void drawParticles(M5Canvas &canvas, Particle *list, int count) {
  for (int i = 0; i < count; i++) {
    if (list[i].life == 0) continue;
    int s = list[i].size;
    canvas.fillRect(list[i].x - (list[i].x % kScale), list[i].y - (list[i].y % kScale), s, s, list[i].color);
  }
}

void drawBitmap(M5Canvas &canvas, int x, int y, const uint8_t *rows, int w, int h, uint16_t color) {
  for (int row = 0; row < h; row++) {
    uint8_t bits = rows[row];
    for (int col = 0; col < w; col++) {
      if (bits & (0x80 >> col)) {
        canvas.fillRect(x + col, y + row, 1, 1, color);
      }
    }
  }
}

void plotAura(M5Canvas &canvas, int cx, int cy, int radius, uint16_t color) {
  for (int a = 0; a < 360; a += 10) {
    float rad = a * 0.0174533f;
    int px = cx + (int)(cosf(rad) * radius);
    int py = cy + (int)(sinf(rad) * (radius * 0.62f));
    px -= px % kScale;
    py -= py % kScale;
    if (px < 0 || py < kOriginY || px >= kScreenW || py >= kFlameBottom) continue;
    canvas.fillRect(px, py, kScale, kScale, color);
  }
}

}  // namespace

void pixelFireBegin() {
  memset(g_heat, 0, sizeof(g_heat));
  memset(g_sparks, 0, sizeof(g_sparks));
  memset(g_smoke, 0, sizeof(g_smoke));
  buildPalettes();
  buildRainbow(0);
}

void pixelFireSetSpell(uint8_t spell) {
  g_spell = spell % 7;
}

void pixelFireSetDrive(float intensity01, bool charging, float charge01, bool lit) {
  if (intensity01 < 0) intensity01 = 0;
  if (intensity01 > 1) intensity01 = 1;
  g_intensity = intensity01;
  g_charging = charging;
  g_charge = charge01;
  g_lit = lit;
}

void pixelFireCast() {
  g_cast_until = millis() + 320;
  g_extinguishing = false;
  int cx = coreX();
  int cy = coreY();
  for (int i = 0; i < 22; i++) {
    float ang = (float)i * 0.2856f;
    int vx = (int)(cosf(ang) * (3.0f + (i & 1)));
    int vy = (int)(sinf(ang) * (3.0f + (i & 1)));
    uint8_t tone = (uint8_t)(24 + (i % 8));
    spawnSpark(cx, cy, vx, vy, heatColor(tone), 3, 0);
  }
  for (int y = kH - 10; y < kH; y++) {
    for (int x = kW / 2 - 6; x <= kW / 2 + 6; x++) {
      g_heat[y * kW + x] = 31;
    }
  }
}

void pixelFireSetBlank(bool blank) {
  g_blank = blank;
  if (blank && !g_extinguishing) {
    memset(g_heat, 0, sizeof(g_heat));
  }
}

void pixelFireWake() {
  g_blank = false;
  g_extinguishing = false;
}

void pixelFireExtinguish() {
  g_extinguishing = true;
  g_blank = true;
  g_extinguish_until = millis() + 700;
  g_intensity = 0;
  for (int x = 0; x < kW; x++) {
    g_heat[(kH - 1) * kW + x] = 0;
    g_heat[(kH - 2) * kW + x] = 0;
  }
  for (int i = 0; i < 10; i++) {
    spawnSmoke(36 + (int)(rnd() % 64), 150 - (int)(rnd() % 40));
  }
}

void pixelFireTick() {
  if (g_spell == 5) {
    buildRainbow((uint8_t)(millis() / 30));
  }

  float drive = visualDrive();
  updateFlameShape(drive);
  uint8_t seed = 0;
  if (!g_extinguishing) {
    seed = (uint8_t)(18 + drive * 13);
    if (g_charging) {
      seed = (uint8_t)(20 + drive * 11);
    }
    if (seed > 31) seed = 31;
  } else if (millis() > g_extinguish_until) {
    g_extinguishing = false;
    if (g_blank) {
      memset(g_heat, 0, sizeof(g_heat));
    }
  }

  if (g_blank && !g_extinguishing) {
    memset(g_heat, 0, sizeof(g_heat));
    stepParticles();
    return;
  }

  int flicker_h = g_flame_h - (int)(rnd() % 3);
  if (flicker_h < 14) flicker_h = 14;

  for (int row = 0; row < 3; row++) {
    int y = kH - 1 - row;
    int half = taperHalf(row);
    for (int x = 0; x < kW; x++) {
      int dx = x - kW / 2;
      if (dx < 0) dx = -dx;
      uint8_t value = 0;
      if (seed > 0 && dx <= half) {
        float nx = (float)dx / (float)(half + 1);
        float bell = 1.0f - nx * nx;
        bell *= bell;
        int hot = (int)(seed * bell + 0.5f) - row + (int)(rnd() % 2);
        if (g_charging && dx < 4) {
          hot += 1 + (int)(g_charge * 3);
        }
        if (millis() < g_cast_until && dx < 5) {
          hot = 31;
        }
        if (hot < 0) hot = 0;
        if (hot > 31) hot = 31;
        value = (uint8_t)hot;
      }
      g_heat[y * kW + x] = value;
    }
  }

  memcpy(g_next, g_heat, sizeof(g_heat));
  memset(g_next, 0, (size_t)(kW * (kH - 3)));
  for (int y = 1; y < kH; y++) {
    int rise = kH - y;
    int allow = taperHalf(rise);
    for (int x = 0; x < kW; x++) {
      int src = g_heat[y * kW + x];
      if (src == 0) {
        continue;
      }
      int dx = x - kW / 2;
      if (dx < 0) dx = -dx;
      int decay = 0;
      if ((rnd() & 3) == 0) decay = 1;
      if (dx + 1 >= allow) decay += 1;
      if (rise > flicker_h * 2 / 3) decay += 1;
      if (rise >= flicker_h) decay += 3;
      int dst = x;
      int center = kW / 2;
      uint16_t drift = rnd() % 6;
      if (x < center) {
        if (drift == 0) dst--;
        else if (drift <= 2 || dx + 1 >= allow) dst++;
      } else if (x > center) {
        if (drift == 0) dst++;
        else if (drift <= 2 || dx + 1 >= allow) dst--;
      } else if (drift == 0) {
        dst--;
      } else if (drift == 1) {
        dst++;
      }
      if (dst < 1) dst = 1;
      if (dst > kW - 2) dst = kW - 2;
      int next = src - decay;
      if (g_extinguishing && next > 0) {
        next -= 1;
      }
      if (next < 0) next = 0;
      int dest_dx = dst - center;
      if (dest_dx < 0) dest_dx = -dest_dx;
      if (dest_dx > allow + 1) {
        next = 0;
      }
      uint8_t &cell = g_next[(y - 1) * kW + dst];
      if ((uint8_t)next > cell) {
        cell = (uint8_t)next;
      }
    }
  }
  memcpy(g_heat, g_next, sizeof(g_heat));

  for (int y = 0; y < kH; y++) {
    int rise = kH - 1 - y;
    int allow = taperHalf(rise);
    if (rise >= flicker_h) {
      allow = 0;
    }
    for (int x = 0; x < kW; x++) {
      int dx = x - kW / 2;
      if (dx < 0) dx = -dx;
      if (allow == 0 || dx > allow) {
        g_heat[y * kW + x] = 0;
      }
    }
  }

  if (!g_extinguishing && (rnd() % 14) == 0) {
    int tip_y = kFlameBottom - flicker_h * kScale - 3;
    int tip_x = coreX() + (int)(rnd() % 7) - 3;
    spawnSpark(tip_x, tip_y, (int)(rnd() % 3) - 1, -2, heatColor((uint8_t)(22 + rnd() % 8)), 3, 0);
  }

  if (g_charging) {
    int period = 3 - (int)(g_charge * 2);
    if (period < 1) period = 1;
    if ((rnd() % period) == 0) {
      bool left = (rnd() & 1) != 0;
      int shoulder = g_base_half * kScale + 6;
      int x = left ? (coreX() - shoulder) : (coreX() + shoulder);
      int y = kFlameBottom - 10 - (int)(rnd() % (18 + (int)(g_charge * 28)));
      uint8_t tone = (uint8_t)(18 + (int)(g_charge * 10) + (rnd() % 4));
      if (tone > 31) tone = 31;
      spawnSpark(x, y, left ? 2 : -2, -1, heatColor(tone), 3, 1);
    }
  }
  if (g_extinguishing && (rnd() % 3) == 0) {
    spawnSmoke(48 + (int)(rnd() % 40), 150 - (int)(rnd() % 36));
  }

  stepParticles();
}

void pixelFireDraw(M5Canvas &canvas) {
  for (int y = 0; y < kH; y++) {
    for (int x = 0; x < kW; x++) {
      uint8_t heat = g_heat[y * kW + x];
      if (heat == 0) continue;
      if (g_charging && heat >= 18) {
        int lift = (int)(g_charge * 6);
        heat = (uint8_t)(heat + lift > 31 ? 31 : heat + lift);
      }
      canvas.fillRect(kOriginX + x * kScale, kOriginY + y * kScale, kScale, kScale, heatColor(heat));
    }
  }

  if (g_charging) {
    float rate = 0.006f + g_charge * 0.016f;
    float pulse = 0.5f + 0.5f * sinf(millis() * rate);
    int cx = coreX();
    int cy = kFlameBottom - 22;
    int rings = 2 + (int)(g_charge * 3);
    for (int ring = 0; ring < rings; ring++) {
      int radius = 8 + ring * 5 + (int)(pulse * (3 + g_charge * 5));
      uint8_t tone = (uint8_t)(16 + ring * 3 + (int)(g_charge * 6) + (int)(pulse * 3));
      if (tone > 30) tone = 30;
      plotAura(canvas, cx, cy, radius, heatColor(tone));
    }
  }

  if (millis() < g_cast_until) {
    int age = 320 - (int)(g_cast_until - millis());
    int reach = 10 + age / 6;
    int cx = coreX();
    int cy = coreY();
    for (int arm = 0; arm < 8; arm++) {
      float rad = arm * 0.785398f;
      for (int d = 6; d < reach; d += 3) {
        int px = cx + (int)(cosf(rad) * d);
        int py = cy + (int)(sinf(rad) * d);
        px -= px % kScale;
        py -= py % kScale;
        uint8_t tone = (uint8_t)(22 + ((d + arm) & 7));
        canvas.fillRect(px, py, kScale, kScale, heatColor(tone));
      }
    }
    canvas.fillRect(cx - 6, cy - 6, 12, 12, heatColor(31));
    canvas.fillRect(cx - 3, cy - 3, 6, 6, heatColor(28));
  }

  drawParticles(canvas, g_smoke, kSmokeMax);
  drawParticles(canvas, g_sparks, kSparkMax);
}

uint16_t pixelFireTone(uint8_t heat) {
  return heatColor(heat);
}

int pixelFireBottom() {
  return kFlameBottom;
}

void pixelHudDraw(M5Canvas &canvas, bool connected, bool connecting, bool voltage_low,
                  const char *voltage_text, int battery_pct, const char *mode_glyph,
                  const char *vol_glyph) {
  static const uint8_t ble_on[] = {0x18, 0x24, 0x5A, 0x24, 0x5A, 0x24, 0x18, 0x00};
  static const uint8_t ble_off[] = {0x18, 0x24, 0x42, 0x24, 0x42, 0x24, 0x18, 0x00};
  static const uint8_t bolt[] = {0x10, 0x30, 0x60, 0xF8, 0x30, 0x60, 0x40, 0x00};
  static const uint8_t batt[] = {0x7E, 0x42, 0x5A, 0x5A, 0x5A, 0x42, 0x7E, 0x18};

  uint16_t ble_color = connected ? 0x07FF : 0xFD20;
  drawBitmap(canvas, 4, 6, connected ? ble_on : ble_off, 8, 8, ble_color);

  uint16_t dot = 0x07E0;
  if (!connected) {
    bool pulse = ((millis() / 350) & 1) != 0;
    if (connecting) {
      dot = pulse ? 0xFFE0 : 0x9400;
    } else {
      dot = pulse ? 0xB400 : 0x6180;
    }
  }
  canvas.fillRect(15, 8, 4, 4, dot);

  canvas.setFont(&fonts::efontCN_12);
  if (mode_glyph != nullptr && mode_glyph[0] != 0) {
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(0xFFE0, 0x0841);
    canvas.drawString(mode_glyph, 22, 10);
  }

  canvas.setFont(&fonts::efontCN_12);
  canvas.setTextDatum(middle_left);
  int volt_w = canvas.textWidth(voltage_text);
  int group_w = 8 + 3 + volt_w;
  int group_x = 62 - group_w / 2;
  uint16_t volt_color = voltage_low ? 0xF800 : 0xFFFF;
  drawBitmap(canvas, group_x, 6, bolt, 8, 8, voltage_low ? 0xF800 : 0xFFE0);
  canvas.setTextColor(volt_color, 0x0841);
  canvas.drawString(voltage_text, group_x + 11, 10);

  if (battery_pct < 0) battery_pct = 0;
  if (battery_pct > 100) battery_pct = 100;
  char pct[8];
  snprintf(pct, sizeof(pct), "%d%%", battery_pct);
  canvas.setTextDatum(top_right);
  canvas.setTextColor(battery_pct < 20 ? 0xF800 : 0xFFFF, 0x0841);
  canvas.drawString(pct, 131, 4);
  int pct_w = canvas.textWidth(pct);
  int batt_x = 131 - pct_w - 3 - 8;
  if (vol_glyph != nullptr && vol_glyph[0] != 0) {
    canvas.setTextDatum(middle_right);
    canvas.setTextColor(0xC618, 0x0841);
    canvas.drawString(vol_glyph, batt_x - 3, 10);
  }
  drawBitmap(canvas, batt_x, 6, batt, 8, 8, battery_pct < 20 ? 0xF800 : 0xFFFF);
  int fill = (battery_pct * 4) / 100;
  for (int i = 0; i < fill; i++) {
    canvas.fillRect(batt_x + 2, 11 - i, 4, 1, battery_pct < 20 ? 0xF800 : 0x07E0);
  }
}
