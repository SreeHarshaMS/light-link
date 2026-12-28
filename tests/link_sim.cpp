// Simulates the sender and camera, then decodes with the real receiver code.
// Run: g++ -O2 -o link_sim tests/link_sim.cpp && ./link_sim   (exit code 1 = a wrong word or missed error)
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

#include "../light_rx/light_decode.h"
std::mt19937 g(5);
auto U = [](double a, double b) { return std::uniform_real_distribution<>(a, b)(g); };
std::string rmsg() {
  int n = 1 + g() % 14;
  std::string s;
  while (n--) s += (char)(32 + g() % 95);
  return s;
}
int main() {
  // every 1- and 2-bit error must be caught
  int wrongTotal = 0;
  int missed = 0;
  for (int h = 0; h < 2048; h++) {
    int w = h << 5 | lp_crc5(h);
    for (int i = 0; i < 16; i++)
      for (int j = i; j < 16; j++) {
        int e = w ^ (1 << i) ^ (i == j ? 0 : 1 << j);
        if (lp_crc5(e >> 5) == (e & 31)) missed++;
      }
  }
  printf("undetected 1/2-bit errors: %d\n", missed);
  uint8_t sl[LP_MAX_SLOTS];
  printf("15 chars rejected: %s, empty rejected: %s\n",
         lp_build_message("123456789012345", sl) ? "NO" : "yes", lp_build_message("", sl) ? "NO" : "yes");
  // frames every ~159 ms; optional message switch part way through
  for (int mode = 0; mode < 3; mode++) {
    int right = 0, wrong = 0, none = 0, badpk = 0;
    double tsum = 0, tmax = 0;
    int N = mode == 0 ? 500 : 2000;
    for (int k = 0; k < N; k++) {
      std::string m1 = mode == 0 ? "HELLO" : rmsg(), m2 = mode == 2 ? rmsg() : m1;
      if (mode == 2) {
        m2 = m1;
        m2[g() % m2.size()] = (char)(32 + g() % 95);
        if (g() % 2) m2 = rmsg();
      }
      static uint8_t s1[70000], s2[70000];
      const int n1 = 70000, n2 = 70000;
      static lp_tx_t T;
      lp_tx_start(&T, m1.c_str());
      for (auto& x : s1) x = lp_tx_next(&T);
      lp_tx_start(&T, m2.c_str());
      for (auto& x : s2) x = lp_tx_next(&T);
      double per = mode == 0 ? 159 : U(75, 240);
      double sw = mode == 2 ? U(500, 6000) : 1e18, t = U(0, 600);
      LightMessage M;
      bool done = false;
      double t0 = t;
      while (t < t0 + 60000 && !done) {
        float r[240];
        for (int y = 0; y < 240; y++) {
          double on = 0;
          for (int q = 0; q < 4; q++) {
            double ms = t + (y + q / 4.0) / LD_ROWS_PER_SLOT;
            const uint8_t* s = ms < sw + t0 ? s1 : s2;
            int n = ms < sw + t0 ? n1 : n2;
            on += s[(long)ms % n] / 4.0;
          }
          r[y] = std::max(0.0, 5 + on * (80 - 0.3 * y) + std::normal_distribution<>(0, 4)(g));
        }
        LightPacket p[2];
        int c = ldDecode(r, 240, p, 2);
        for (int i = 0; i < c; i++) {
          auto ok = [&](const std::string& m) {
            return p[i].index == 15   ? p[i].value == lp_message_check(m.c_str(), m.size())
                   : p[i].index == 14 ? p[i].value == m.size()
                                      : p[i].index < m.size() && m[p[i].index] == p[i].value;
          };
          if (!ok(m1) && !ok(m2)) badpk++;
          if (M.add(p[i])) {
            std::string w = M.text;
            if (w == m1 || w == m2) {
              if (w == m2 && (mode < 2 || t > t0 + sw)) {
                right++;
                done = true;
                tsum += t - t0;
                tmax = std::max(tmax, t - t0);
              }
            } else {
              wrong++;
            }
            M.clear();
            if (done) break;
          }
        }
        t += per + U(-3, 3);
      }
      if (!done) none++;
    }
    wrongTotal += wrong;
    printf("%-26s right %d, wrong words %d, timed out %d, bad packets %d, avg %.1f s, worst %.1f s\n",
           mode == 0   ? "HELLO:"
           : mode == 1 ? "random messages:"
                       : "message changed mid-way:",
           right, wrong, none, badpk, tsum / std::max(right, 1) / 1000, tmax / 1000);
  }
  int fp = 0;
  for (int k = 0; k < 20000; k++) {
    float r[240];
    for (float& x : r) x = std::max(0.0, 40 + std::normal_distribution<>(0, 15)(g));
    LightPacket p[2];
    fp += ldDecode(r, 240, p, 2);
  }
  printf("false packets in 20000 noise frames: %d\n", fp);
  return (missed || wrongTotal) ? 1 : 0;
}
