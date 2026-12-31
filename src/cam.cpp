#include <Arduino.h>
#include "esp_camera.h"

// Brochage caméra du XIAO ESP32S3 Sense
#define PWDN_GPIO_NUM  -1
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM  10
#define SIOD_GPIO_NUM  40
#define SIOC_GPIO_NUM  39
#define Y9_GPIO_NUM    48
#define Y8_GPIO_NUM    11
#define Y7_GPIO_NUM    12
#define Y6_GPIO_NUM    14
#define Y5_GPIO_NUM    16
#define Y4_GPIO_NUM    18
#define Y3_GPIO_NUM    17
#define Y2_GPIO_NUM    15
#define VSYNC_GPIO_NUM 38
#define HREF_GPIO_NUM  47
#define PCLK_GPIO_NUM  13

bool streaming = false;

void blinkError() {
  pinMode(LED_BUILTIN, OUTPUT);
  while (true) {
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
    delay(150);
  }
}

void setup() {
  Serial.setTxBufferSize(16384);   // à mettre AVANT begin
  Serial.begin(115200);
  Serial.setTxTimeoutMs(1000);
  
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);          // LED éteinte

  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 24000000;   // au lieu de 20000000
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size   = FRAMESIZE_FHD;   // 1280x720. Autres : SXGA, UXGA, FHD (1920x1080, si OV3660/OV5640)
  config.jpeg_quality = 20;
  config.fb_count     = 2;
  config.fb_location  = CAMERA_FB_IN_PSRAM;
  config.grab_mode    = CAMERA_GRAB_LATEST;

  if (esp_camera_init(&config) != ESP_OK) blinkError();

  sensor_t *s = esp_camera_sensor_get();
  // Si l'image est à l'envers ou en miroir, décommente :
  // s->set_vflip(s, 1);
  // s->set_hmirror(s, 1);
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'S') { streaming = true;  digitalWrite(LED_BUILTIN, LOW);  }
    if (c == 'E') { streaming = false; digitalWrite(LED_BUILTIN, HIGH); }
  }

  if (!streaming) { delay(10); return; }

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) return;

  uint32_t len = fb->len;
  uint8_t header[6] = {0xAA, 0x55,
                       (uint8_t)(len), (uint8_t)(len >> 8),
                       (uint8_t)(len >> 16), (uint8_t)(len >> 24)};
  Serial.write(header, 6);
  Serial.write(fb->buf, len);
  esp_camera_fb_return(fb);
}