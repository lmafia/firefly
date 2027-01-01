#include "gesture.h"

#include <math.h>
#include <string.h>

namespace {

constexpr int kRawMax = 160;
constexpr int kNormN = 40;
constexpr float kMinStep = 0.35f;
constexpr float kSquare = 64.0f;
constexpr float kScoreMin = 0.56f;
constexpr float kScoreFloor = 0.46f;
constexpr uint32_t kReleaseTrimMs = 50;
constexpr int kMinRecognizePts = 6;

struct Pt {
  float x;
  float y;
  uint32_t ms;
};

Pt g_raw[kRawMax];
int g_raw_n = 0;
float g_x = 0;
float g_y = 0;
Pt g_norm[kNormN];
Pt g_tpl[7][kNormN];
bool g_tpl_ready = false;

float dist(const Pt &a, const Pt &b) {
  float dx = a.x - b.x;
  float dy = a.y - b.y;
  return sqrtf(dx * dx + dy * dy);
}

float pathLength(const Pt *pts, int n) {
  float len = 0;
  for (int i = 1; i < n; i++) {
    len += dist(pts[i - 1], pts[i]);
  }
  return len;
}

void resample(const Pt *src, int src_n, Pt *dst, int dst_n) {
  float interval = pathLength(src, src_n) / (float)(dst_n - 1);
  if (interval < 0.001f) {
    for (int i = 0; i < dst_n; i++) {
      dst[i] = src[0];
    }
    return;
  }
  dst[0] = src[0];
  float acc = 0;
  int out = 1;
  Pt prev = src[0];
  for (int i = 1; i < src_n && out < dst_n; i++) {
    float d = dist(prev, src[i]);
    if (acc + d >= interval) {
      float t = (interval - acc) / d;
      Pt q;
      q.x = prev.x + t * (src[i].x - prev.x);
      q.y = prev.y + t * (src[i].y - prev.y);
      dst[out++] = q;
      prev = q;
      acc = 0;
      i--;
    } else {
      acc += d;
      prev = src[i];
    }
  }
  while (out < dst_n) {
    dst[out++] = src[src_n - 1];
  }
}

void normalizeInto(const Pt *src, int n, Pt *dst) {
  float minx = src[0].x, maxx = src[0].x;
  float miny = src[0].y, maxy = src[0].y;
  float cx = 0, cy = 0;
  for (int i = 0; i < n; i++) {
    if (src[i].x < minx) minx = src[i].x;
    if (src[i].x > maxx) maxx = src[i].x;
    if (src[i].y < miny) miny = src[i].y;
    if (src[i].y > maxy) maxy = src[i].y;
    cx += src[i].x;
    cy += src[i].y;
  }
  cx /= (float)n;
  cy /= (float)n;
  float w = maxx - minx;
  float h = maxy - miny;
  float scale = (w > h) ? w : h;
  if (scale < 0.001f) scale = 0.001f;
  for (int i = 0; i < n; i++) {
    dst[i].x = (src[i].x - cx) * (kSquare / scale);
    dst[i].y = (src[i].y - cy) * (kSquare / scale);
  }
}

float pathDistance(const Pt *a, const Pt *b, int n) {
  float sum = 0;
  for (int i = 0; i < n; i++) {
    sum += dist(a[i], b[i]);
  }
  return sum / (float)n;
}

void addPoint(Pt *pts, int *n, float x, float y) {
  if (*n >= kNormN) {
    return;
  }
  pts[*n].x = x;
  pts[*n].y = y;
  pts[*n].ms = 0;
  (*n)++;
}

void addSegment(Pt *pts, int *n, float x0, float y0, float x1, float y1, int steps, bool skip_first) {
  int start = skip_first ? 1 : 0;
  for (int i = start; i < steps; i++) {
    float t = (steps <= 1) ? 0.0f : ((float)i / (float)(steps - 1));
    addPoint(pts, n, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t);
  }
}

void buildLine(Pt *pts, int *n, bool left_to_right) {
  *n = 0;
  for (int i = 0; i < kNormN; i++) {
    float t = (float)i / (float)(kNormN - 1);
    float x = left_to_right ? (-32.0f + 64.0f * t) : (32.0f - 64.0f * t);
    addPoint(pts, n, x, 0);
  }
}

void buildDown(Pt *pts, int *n) {
  *n = 0;
  for (int i = 0; i < kNormN; i++) {
    float t = (float)i / (float)(kNormN - 1);
    addPoint(pts, n, 0, -32.0f + 64.0f * t);
  }
}

void buildCircle(Pt *pts, int *n, bool clockwise) {
  *n = 0;
  for (int i = 0; i < kNormN; i++) {
    float t = (float)i / (float)(kNormN - 1);
    float ang = clockwise ? (t * 6.2831853f) : (-t * 6.2831853f);
    addPoint(pts, n, 32.0f * cosf(ang), 32.0f * sinf(ang));
  }
}

void buildCaret(Pt *pts, int *n) {
  *n = 0;
  for (int i = 0; i < 20; i++) {
    float t = (float)i / 19.0f;
    addPoint(pts, n, -28.0f + 28.0f * t, 24.0f - 48.0f * t);
  }
  for (int i = 1; i < 20; i++) {
    float t = (float)i / 19.0f;
    addPoint(pts, n, 28.0f * t, -24.0f + 48.0f * t);
  }
}

void buildVee(Pt *pts, int *n) {
  *n = 0;
  for (int i = 0; i < 20; i++) {
    float t = (float)i / 19.0f;
    addPoint(pts, n, -28.0f + 28.0f * t, -24.0f + 48.0f * t);
  }
  for (int i = 1; i < 20; i++) {
    float t = (float)i / 19.0f;
    addPoint(pts, n, 28.0f * t, 24.0f - 48.0f * t);
  }
}

void buildCross(Pt *pts, int *n, bool down_first) {
  *n = 0;
  if (down_first) {
    addSegment(pts, n, 0.0f, -32.0f, 0.0f, 32.0f, 16, false);
    addSegment(pts, n, 0.0f, 32.0f, -32.0f, 0.0f, 8, true);
    addSegment(pts, n, -32.0f, 0.0f, 32.0f, 0.0f, 16, true);
  } else {
    addSegment(pts, n, -32.0f, 0.0f, 32.0f, 0.0f, 16, false);
    addSegment(pts, n, 32.0f, 0.0f, 0.0f, -32.0f, 8, true);
    addSegment(pts, n, 0.0f, -32.0f, 0.0f, 32.0f, 16, true);
  }
}

void prepareTemplate(Pt *dst, const Pt *src, int n) {
  Pt tmp[kNormN];
  resample(src, n, tmp, kNormN);
  normalizeInto(tmp, kNormN, dst);
}

void ensureTemplates() {
  if (g_tpl_ready) {
    return;
  }
  Pt raw[kNormN];
  int n = 0;
  buildLine(raw, &n, true);
  prepareTemplate(g_tpl[0], raw, n);
  buildCross(raw, &n, true);
  prepareTemplate(g_tpl[1], raw, n);
  buildCircle(raw, &n, true);
  prepareTemplate(g_tpl[2], raw, n);
  buildCaret(raw, &n);
  prepareTemplate(g_tpl[3], raw, n);
  buildVee(raw, &n);
  prepareTemplate(g_tpl[4], raw, n);
  buildDown(raw, &n);
  prepareTemplate(g_tpl[5], raw, n);
  buildLine(raw, &n, false);
  prepareTemplate(g_tpl[6], raw, n);
  g_tpl_ready = true;
}

float scoreAgainst(const Pt *sample, const Pt *tpl) {
  float d = pathDistance(sample, tpl, kNormN);
  float score = 1.0f - d / (0.5f * sqrtf(2.0f * kSquare * kSquare));
  if (score < 0) score = 0;
  return score;
}

GestureId heuristic(const Pt *pts, int n) {
  float minx = pts[0].x, maxx = pts[0].x;
  float miny = pts[0].y, maxy = pts[0].y;
  for (int i = 1; i < n; i++) {
    if (pts[i].x < minx) minx = pts[i].x;
    if (pts[i].x > maxx) maxx = pts[i].x;
    if (pts[i].y < miny) miny = pts[i].y;
    if (pts[i].y > maxy) maxy = pts[i].y;
  }
  float w = maxx - minx;
  float h = maxy - miny;
  float dx = pts[n - 1].x - pts[0].x;
  float dy = pts[n - 1].y - pts[0].y;
  float len = pathLength(pts, n);
  float chord = sqrtf(dx * dx + dy * dy);
  float straight = (len > 0.001f) ? (chord / len) : 0;

  if (straight > 0.78f && w > h * 1.7f) {
    return GESTURE_LINE;
  }
  if (straight > 0.78f && h > w * 1.7f && dy > 0) {
    return GESTURE_DOWN;
  }

  float close = dist(pts[0], pts[n - 1]);
  float span = (w > h) ? w : h;
  if (span > 8.0f && close < span * 0.38f && w > 10.0f && h > 10.0f) {
    return GESTURE_CIRCLE;
  }

  int peak = 0;
  int valley = 0;
  for (int i = 1; i < n; i++) {
    if (pts[i].y < pts[peak].y) peak = i;
    if (pts[i].y > pts[valley].y) valley = i;
  }
  if (peak > 3 && peak < n - 4 && pts[peak].y < pts[0].y - h * 0.25f &&
      pts[peak].y < pts[n - 1].y - h * 0.25f && h > w * 0.55f) {
    return GESTURE_CARET;
  }
  if (valley > 3 && valley < n - 4 && pts[valley].y > pts[0].y + h * 0.25f &&
      pts[valley].y > pts[n - 1].y + h * 0.25f && h > w * 0.55f) {
    return GESTURE_VEE;
  }

  int x_cross = 0;
  int y_cross = 0;
  float cx = 0, cy = 0;
  for (int i = 0; i < n; i++) {
    cx += pts[i].x;
    cy += pts[i].y;
  }
  cx /= (float)n;
  cy /= (float)n;
  for (int i = 1; i < n; i++) {
    if ((pts[i - 1].x - cx) * (pts[i].x - cx) < 0) x_cross++;
    if ((pts[i - 1].y - cy) * (pts[i].y - cy) < 0) y_cross++;
  }
  if (x_cross >= 1 && y_cross >= 1 && w > 10.0f && h > 10.0f && straight < 0.82f) {
    return GESTURE_CROSS;
  }
  return GESTURE_NONE;
}

}  // namespace

void gestureBegin() {
  ensureTemplates();
  gestureReset();
}

void gestureReset() {
  g_raw_n = 0;
  g_x = 0;
  g_y = 0;
}

void gestureAddSample(float yaw_dps, float pitch_dps, float dt_s) {
  if (dt_s <= 0.0f || dt_s > 0.05f) {
    dt_s = 0.012f;
  }
  g_x += yaw_dps * dt_s;
  g_y += pitch_dps * dt_s;
  uint32_t now = millis();
  if (g_raw_n == 0) {
    g_raw[0].x = g_x;
    g_raw[0].y = g_y;
    g_raw[0].ms = now;
    g_raw_n = 1;
    return;
  }
  Pt next = {g_x, g_y, now};
  if (dist(g_raw[g_raw_n - 1], next) < kMinStep) {
    return;
  }
  if (g_raw_n < kRawMax) {
    g_raw[g_raw_n++] = next;
  } else {
    memmove(g_raw, g_raw + 1, sizeof(Pt) * (kRawMax - 1));
    g_raw[kRawMax - 1] = next;
  }
}

void gestureTrimRelease() {
  uint32_t now = millis();
  while (g_raw_n > kMinRecognizePts && (now - g_raw[g_raw_n - 1].ms) <= kReleaseTrimMs) {
    g_raw_n--;
  }
}

bool gestureHasTrail() {
  return g_raw_n >= 2;
}

uint8_t gesturePointCount() {
  return (uint8_t)g_raw_n;
}

void gestureDrawTrail(M5Canvas &canvas, uint16_t color) {
  if (g_raw_n < 2) {
    return;
  }
  float minx = g_raw[0].x, maxx = g_raw[0].x;
  float miny = g_raw[0].y, maxy = g_raw[0].y;
  for (int i = 1; i < g_raw_n; i++) {
    if (g_raw[i].x < minx) minx = g_raw[i].x;
    if (g_raw[i].x > maxx) maxx = g_raw[i].x;
    if (g_raw[i].y < miny) miny = g_raw[i].y;
    if (g_raw[i].y > maxy) maxy = g_raw[i].y;
  }
  float w = maxx - minx;
  float h = maxy - miny;
  float scale = (w > h) ? w : h;
  if (scale < 8.0f) scale = 8.0f;
  const float box = 92.0f;
  const float ox = 67.0f;
  const float oy = 112.0f;
  int px = 0, py = 0;
  for (int i = 0; i < g_raw_n; i++) {
    int x = (int)(ox + (g_raw[i].x - (minx + maxx) * 0.5f) * (box / scale) + 0.5f);
    int y = (int)(oy + (g_raw[i].y - (miny + maxy) * 0.5f) * (box / scale) + 0.5f);
    if (i > 0) {
      canvas.drawLine(px, py, x, y, color);
      canvas.drawLine(px + 1, py, x + 1, y, color);
    }
    px = x;
    py = y;
  }
  canvas.fillCircle(px, py, 2, 0xFFFF);
}

GestureId gestureRecognize() {
  ensureTemplates();
  if (g_raw_n < kMinRecognizePts || pathLength(g_raw, g_raw_n) < 12.0f) {
    return GESTURE_NONE;
  }
  resample(g_raw, g_raw_n, g_norm, kNormN);
  Pt sample[kNormN];
  normalizeInto(g_norm, kNormN, sample);

  float best = 0;
  GestureId best_id = GESTURE_NONE;
  float scores[6] = {0};
  scores[0] = scoreAgainst(sample, g_tpl[0]);
  float line_rev = scoreAgainst(sample, g_tpl[6]);
  if (line_rev > scores[0]) scores[0] = line_rev;
  scores[1] = scoreAgainst(sample, g_tpl[1]);
  Pt cross_alt_raw[kNormN];
  int cross_n = 0;
  buildCross(cross_alt_raw, &cross_n, false);
  Pt cross_alt[kNormN];
  prepareTemplate(cross_alt, cross_alt_raw, cross_n);
  float cross2 = scoreAgainst(sample, cross_alt);
  if (cross2 > scores[1]) scores[1] = cross2;
  scores[2] = scoreAgainst(sample, g_tpl[2]);
  Pt circle_ccw_raw[kNormN];
  int circle_n = 0;
  buildCircle(circle_ccw_raw, &circle_n, false);
  Pt circle_ccw[kNormN];
  prepareTemplate(circle_ccw, circle_ccw_raw, circle_n);
  float circle2 = scoreAgainst(sample, circle_ccw);
  if (circle2 > scores[2]) scores[2] = circle2;
  scores[3] = scoreAgainst(sample, g_tpl[3]);
  scores[4] = scoreAgainst(sample, g_tpl[4]);
  scores[5] = scoreAgainst(sample, g_tpl[5]);

  for (int i = 0; i < 6; i++) {
    if (scores[i] > best) {
      best = scores[i];
      best_id = (GestureId)(i + 1);
    }
  }

  GestureId hint = heuristic(g_norm, kNormN);
  if (hint != GESTURE_NONE) {
    float hint_score = scores[hint - 1];
    if (hint_score + 0.06f >= best) {
      best_id = hint;
      best = hint_score > best ? hint_score : best;
    }
  }
  if (best < kScoreMin && hint == GESTURE_NONE) {
    return GESTURE_NONE;
  }
  if (best < kScoreFloor) {
    return GESTURE_NONE;
  }
  return best_id;
}

const char *gestureSpellName(GestureId id) {
  switch (id) {
    case GESTURE_LINE: return "Firefly";
    case GESTURE_CROSS: return "Gold";
    case GESTURE_CIRCLE: return "Rainbow";
    case GESTURE_CARET: return "Red";
    case GESTURE_VEE: return "Ice";
    case GESTURE_DOWN: return "Off";
    default: return "";
  }
}
