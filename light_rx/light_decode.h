// Decodes light_tx packets from one grayscale camera frame.
// The packet format is in light_packet.h.
// Plain C++ with no Arduino code, so it can also be tested on a PC.
#pragma once
#include <math.h>
#include <stdint.h>
#include "light_packet.h"

static const int   LD_MAX_W = 320, LD_MAX_H = 240;
static const int   LD_SLOTS = LP_SLOTS;
static const float LD_ROWS_PER_SLOT = 3.445f;  // measured with a 500 Hz LED
static const float LD_MIN_SYNC = 0.15f, LD_MIN_BIT = 0.10f;

struct LightPacket { uint8_t index; uint8_t value; float quality; float startRow; };

// Average brightness of each row, using only the columns lit by the LED.
static inline int ldProfile(const uint8_t *buf, int w, int h, float *rows) {
  static uint32_t col[LD_MAX_W];
  static uint16_t use[LD_MAX_W];
  if (w > LD_MAX_W || h > LD_MAX_H) return 0;
  for (int x = 0; x < w; x++) col[x] = 0;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) col[x] += buf[y * w + x];
  uint32_t top = 0;
  for (int x = 0; x < w; x++) if (col[x] > top) top = col[x];
  int n = 0;
  for (int x = 0; x < w; x++) if (col[x] * 2 > top) use[n++] = x;
  if (n == 0) return 0;
  for (int y = 0; y < h; y++) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) sum += buf[y * w + use[i]];
    rows[y] = (float)sum / n;
  }
  return h;
}

static inline float ldAt(const float *rows, int n, float y) {
  int i = (int)y;
  float f = y - i;
  return rows[i] * (1 - f) + rows[i + 1 < n ? i + 1 : n - 1] * f;
}

// Finds valid packets. Returns how many were written to out.
static inline int ldDecode(const float *rows, int n, LightPacket *out, int maxOut) {
  int found = 0;
  float v[LD_SLOTS];
  for (float start = 0.5f; start + LD_SLOTS * LD_ROWS_PER_SLOT < n - 1; start += 0.25f) {
    for (int i = 0; i < LD_SLOTS; i++) {
      float y = start + (i + 0.5f) * LD_ROWS_PER_SLOT;
      v[i] = (ldAt(rows, n, y - 0.7f) + ldAt(rows, n, y) + ldAt(rows, n, y + 0.7f)) / 3;
    }
    float hi = v[0] + v[1] + v[2], lo = v[3] + v[4] + v[5];
    if (fminf(v[0], fminf(v[1], v[2])) <= fmaxf(v[3], fmaxf(v[4], v[5]))) continue;
    if ((hi - lo) / (hi + lo + 6) <= LD_MIN_SYNC) continue;

    uint16_t word = 0;
    float quality = 1;
    for (int i = LP_SYNC_SLOTS; i < LD_SLOTS; i += 2) {
      float d = (v[i] - v[i + 1]) / (v[i] + v[i + 1] + 2);
      word = (uint16_t)(word << 1 | (d > 0));
      quality = fminf(quality, fabsf(d));
    }
    uint16_t head = word >> 5;
    if (quality <= LD_MIN_BIT || lp_crc5(head) != (word & 0x1F)) continue;
    LightPacket p = {(uint8_t)(head >> 7), (uint8_t)(head & 0x7F), quality, start};

    // Neighbouring start positions are the same packet: keep the clearest.
    if (found && start - out[found - 1].startRow <= 2 * LD_ROWS_PER_SLOT) {
      if (quality > out[found - 1].quality) out[found - 1] = p;
    } else if (found < maxOut) {
      out[found++] = p;
    }
  }
  return found;
}

// Collects numbered packets until a whole message passes its check.
struct LightMessage {
  char    text[LP_MAX_CHARS + 1];
  uint8_t value[16];
  bool    have[16];

  LightMessage() { clear(); }
  void clear() {
    for (int i = 0; i < 16; i++) { have[i] = false; value[i] = 0; }
    text[0] = 0;
  }
  // Returns the message length once complete (text is then ready), else 0.
  int add(const LightPacket &p) {
    // A changed value means a new message has started: drop the old pieces.
    if (have[p.index] && value[p.index] != p.value) clear();
    have[p.index] = true;
    value[p.index] = p.value;

    if (!have[LP_LENGTH_INDEX] || !have[LP_CHECK_INDEX]) return 0;
    int n = value[LP_LENGTH_INDEX];
    if (n < 1 || n > LP_MAX_CHARS) return 0;
    for (int i = 0; i < n; i++) {
      if (!have[i]) return 0;
      text[i] = (char)value[i];
    }
    text[n] = 0;
    return lp_message_check(text, n) == value[LP_CHECK_INDEX] ? n : 0;
  }
};
