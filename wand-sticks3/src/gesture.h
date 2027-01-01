#pragma once

#include <M5Unified.h>
#include <stdint.h>

enum GestureId : uint8_t {
  GESTURE_NONE = 0,
  GESTURE_LINE = 1,
  GESTURE_CROSS = 2,
  GESTURE_CIRCLE = 3,
  GESTURE_CARET = 4,
  GESTURE_VEE = 5,
  GESTURE_DOWN = 6,
};

void gestureBegin();
void gestureReset();
void gestureAddSample(float yaw_dps, float pitch_dps, float dt_s);
void gestureTrimRelease();
bool gestureHasTrail();
uint8_t gesturePointCount();
void gestureDrawTrail(M5Canvas &canvas, uint16_t color);
GestureId gestureRecognize();
const char *gestureSpellName(GestureId id);
