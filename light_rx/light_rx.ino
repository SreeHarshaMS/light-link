// light_rx: receives light_tx packets with the ESP32-CAM and prints them live.
// Board: AI Thinker ESP32-CAM, Serial Monitor at 115200.
#include "esp_camera.h"
#include "light_decode.h"

static uint32_t frames, framesWithPacket, packets, decodeUs;
static uint32_t lastStat, wordStart;
static LightMessage message;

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
  dropFrames(4);  // let the sensor settle before switching to manual
  sensor_t *s = esp_camera_sensor_get();
  s->set_exposure_ctrl(s, 0);
  s->set_aec2(s, 0);
  s->set_aec_value(s, 2);   // very short, so the 1 ms slots stay sharp
  s->set_gain_ctrl(s, 0);
  s->set_agc_gain(s, 30);
  dropFrames(4);
  Serial.println("light_rx ready");
  lastStat = wordStart = millis();
}

void dropFrames(int n) {
  while (n-- > 0) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
  }
}

// Sends one raw frame for aiming: "IMG <w> <h> <bytes>\n" then the pixels.
void sendFrame() {
  dropFrames(4);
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

char printable(char c) { return (c >= 32 && c < 127) ? c : '?'; }

void showPacket(const LightPacket &p) {
  if (p.index == LP_LENGTH_INDEX) Serial.printf("RX length = %u quality=%.2f\n", p.value, p.quality);
  else if (p.index == LP_CHECK_INDEX) Serial.printf("RX check quality=%.2f\n", p.quality);
  else Serial.printf("RX letter %u = '%c' quality=%.2f\n", p.index + 1, printable(p.value), p.quality);
}

void loop() {
  handleCommands();

  static float rows[LD_MAX_H];
  LightPacket got[2];
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb) {
    uint32_t t = micros();
    int h = ldProfile(fb->buf, fb->width, fb->height, rows);
    esp_camera_fb_return(fb);
    int n = h ? ldDecode(rows, h, got, 2) : 0;
    decodeUs += micros() - t;
    frames++;
    if (n) framesWithPacket++;
    packets += n;
    for (int i = 0; i < n; i++) {
      showPacket(got[i]);
      if (message.add(got[i])) {
        Serial.printf("WORD \"%s\" in %.1f s\n", message.text, (millis() - wordStart) / 1000.0f);
        message.clear();
        wordStart = millis();
      }
    }
  }

  uint32_t now = millis();
  if (now - lastStat >= 5000) {
    Serial.printf("STAT frames=%lu with_packet=%lu packets=%lu fps=%.1f decode_ms=%.1f\n",
                  (unsigned long)frames, (unsigned long)framesWithPacket, (unsigned long)packets,
                  frames * 1000.0f / (now - lastStat), frames ? decodeUs / 1000.0f / frames : 0.0f);
    frames = framesWithPacket = packets = decodeUs = 0;
    lastStat = now;
  }
}
