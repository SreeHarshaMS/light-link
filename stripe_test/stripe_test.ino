// Stripe test: detects fast LED flicker using the camera's rolling shutter.
// Board: AI Thinker ESP32-CAM, Serial Monitor at 115200.
#include "esp_camera.h"

void setup() {
  Serial.begin(115200);
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_pwdn = 32; c.pin_reset = -1; c.pin_xclk = 0;
  c.pin_sccb_sda = 26; c.pin_sccb_scl = 27;
  c.pin_d7 = 35; c.pin_d6 = 34; c.pin_d5 = 39; c.pin_d4 = 36;
  c.pin_d3 = 21; c.pin_d2 = 19; c.pin_d1 = 18; c.pin_d0 = 5;
  c.pin_vsync = 25; c.pin_href = 23; c.pin_pclk = 22;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_GRAYSCALE;
  c.frame_size = FRAMESIZE_QVGA;
  c.fb_count = 1;
  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    while (true) { Serial.printf("Camera failed: 0x%x\n", err); delay(1000); }
  }
  sensor_t *s = esp_camera_sensor_get();
  Serial.printf("Camera ready, sensor PID 0x%x\n", s->id.PID);
  s->set_exposure_ctrl(s, 0);  // manual exposure
  s->set_aec2(s, 0);
  s->set_aec_value(s, 4);      // very short
  s->set_gain_ctrl(s, 0);
  s->set_agc_gain(s, 10);
}

// Sends one raw grayscale frame: "IMG <w> <h> <bytes>\n" followed by the pixels.
void sendFrame() {
  for (int i = 0; i < 4; i++) {  // drop frames taken before a settings change
    camera_fb_t *old = esp_camera_fb_get();
    if (old) esp_camera_fb_return(old);
  }
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { Serial.println("No frame"); return; }
  Serial.printf("IMG %u %u %u\n", (unsigned)fb->width, (unsigned)fb->height, (unsigned)fb->len);
  Serial.write(fb->buf, fb->len);
  Serial.println("\nEND");
  esp_camera_fb_return(fb);
}

// Commands: p = send photo, e<n> = exposure in lines, g<n> = gain (0-30).
void handleCommands() {
  sensor_t *s = esp_camera_sensor_get();
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == 'p') sendFrame();
    else if (ch == 'e') { int n = Serial.parseInt(); s->set_aec_value(s, n); Serial.printf("exposure=%d\n", n); }
    else if (ch == 'g') { int n = Serial.parseInt(); s->set_agc_gain(s, n); Serial.printf("gain=%d\n", n); }
  }
}

void loop() {
  handleCommands();
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { Serial.println("No frame"); delay(300); return; }
  static float row[240];
  int w = fb->width, h = min((int)fb->height, 240);
  float mean = 0;
  for (int y = 0; y < h; y++) {
    uint32_t sum = 0;
    for (int x = 0; x < w; x++) sum += fb->buf[y * w + x];
    row[y] = (float)sum / w;
    mean += row[y] / h;
  }
  esp_camera_fb_return(fb);

  int stripes = 0;
  bool high = false;
  float lo = 255, hi = -255;
  for (int y = 15; y < h - 15; y++) {
    float avg = 0;
    for (int k = -15; k <= 15; k++) avg += row[y + k];
    float d = row[y] - avg / 31;   // remove slow brightness changes
    lo = min(lo, d); hi = max(hi, d);
    if (!high && d > 3) { high = true; stripes++; }
    if (high && d < -3) high = false;
  }
  Serial.printf("stripes=%d contrast=%.1f brightness=%.1f\n", stripes, hi - lo, mean);
  delay(300);
}
