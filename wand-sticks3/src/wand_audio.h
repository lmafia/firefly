#pragma once

#include <stdint.h>

void wandAudioBegin();
void wandAudioUpdate();
void wandAudioSpell(uint8_t index);
void wandAudioChargeTick(float charge01);
void wandAudioCast();
void wandAudioFizzle();
void wandAudioExtinguish();
void wandAudioConnected();
void wandAudioDisconnected();
void wandAudioSeal();
void wandAudioBrightnessTick();
