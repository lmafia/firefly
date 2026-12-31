#pragma once

#include <M5Unified.h>
#include <stdint.h>

void pixelFireBegin();
void pixelFireSetSpell(uint8_t spell);
void pixelFireSetDrive(float intensity01, bool charging, float charge01, bool lit);
void pixelFireCast();
void pixelFireExtinguish();
void pixelFireSetBlank(bool blank);
void pixelFireWake();
void pixelFireTick();
void pixelFireDraw(M5Canvas &canvas);
void pixelHudDraw(M5Canvas &canvas, bool connected, bool connecting, bool voltage_low,
                  const char *voltage_text, int battery_pct, const char *mode_glyph,
                  const char *vol_glyph);
uint16_t pixelFireTone(uint8_t heat);
int pixelFireBottom();
