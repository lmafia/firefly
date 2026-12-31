#include "wand_audio.h"

#include <M5Unified.h>

namespace {

struct Note {
  uint16_t freq;
  uint16_t ms;
};

Note g_queue[12];
uint8_t g_head = 0;
uint8_t g_count = 0;
uint32_t g_note_until = 0;
uint32_t g_last_charge_tick = 0;

void enqueue(uint16_t freq, uint16_t ms) {
  if (g_count >= 12) {
    return;
  }
  uint8_t slot = (uint8_t)((g_head + g_count) % 12);
  g_queue[slot].freq = freq;
  g_queue[slot].ms = ms;
  g_count++;
}

void playNow(uint16_t freq, uint16_t ms) {
  if (freq == 0) {
    M5.Speaker.stop();
  } else {
    M5.Speaker.tone(freq, ms);
  }
  g_note_until = millis() + ms;
}

}  // namespace

void wandAudioBegin() {
  M5.Speaker.setVolume(48);
  M5.Speaker.begin();
}

void wandAudioSetLevel(uint8_t level) {
  if (level == 1) {
    M5.Speaker.setVolume(0);
  } else if (level == 2) {
    M5.Speaker.setVolume(120);
  } else {
    M5.Speaker.setVolume(48);
  }
}

void wandAudioUpdate() {
  uint32_t now = millis();
  if (g_count == 0 || now < g_note_until) {
    return;
  }
  Note note = g_queue[g_head];
  g_head = (uint8_t)((g_head + 1) % 12);
  g_count--;
  playNow(note.freq, note.ms);
}

void wandAudioSpell(uint8_t index) {
  g_count = 0;
  uint16_t base = (uint16_t)(740 + index * 36);
  playNow(base, 45);
  enqueue((uint16_t)(base + 180), 55);
}

void wandAudioChargeTick(float charge01) {
  uint32_t now = millis();
  if (now - g_last_charge_tick < 110) {
    return;
  }
  g_last_charge_tick = now;
  uint16_t freq = (uint16_t)(280 + charge01 * 620);
  M5.Speaker.tone(freq, 40);
}

void wandAudioCast() {
  g_count = 0;
  playNow(380, 22);
  enqueue(520, 20);
  enqueue(700, 18);
  enqueue(940, 18);
  enqueue(1260, 20);
  enqueue(1680, 22);
  enqueue(1568, 36);
  enqueue(1976, 36);
  enqueue(2349, 42);
  enqueue(2637, 48);
  enqueue(3136, 70);
}

void wandAudioFizzle() {
  g_count = 0;
  playNow(640, 28);
  enqueue(480, 32);
  enqueue(340, 38);
  enqueue(220, 46);
}

void wandAudioExtinguish() {
  g_count = 0;
  playNow(880, 45);
  enqueue(659, 50);
  enqueue(494, 60);
  enqueue(330, 90);
}

void wandAudioConnected() {
  g_count = 0;
  playNow(1319, 60);
  enqueue(1760, 90);
}

void wandAudioDisconnected() {
  g_count = 0;
  playNow(523, 70);
  enqueue(0, 40);
  enqueue(392, 90);
}

void wandAudioSeal() {
  g_count = 0;
  playNow(392, 80);
  enqueue(330, 90);
  enqueue(262, 110);
  enqueue(196, 160);
}

void wandAudioBrightnessTick() {
  M5.Speaker.tone(1480, 16);
}
