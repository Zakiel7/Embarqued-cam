#include <Arduino.h>
#include "esp_camera.h"
#include "ESP_I2S.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"

// Brochage caméra XIAO ESP32S3 Sense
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

const int SAMPLE_RATE = 16000;

I2SClass I2S;
StreamBufferHandle_t audioBuf;
volatile bool streaming = false;
int64_t startUs = 0;
uint32_t audioBytesSent = 0;

void blinkError() {
  while (true) {
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
    delay(150);
  }
}

// Paquet : AA 55 | type (1) | longueur (4) | timestamp ms (4) | données
void sendPacket(char type, const uint8_t *data, uint32_t len, uint32_t ts) {
  uint8_t h[11] = {0xAA, 0x55, (uint8_t)type,
                   (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24),
                   (uint8_t)ts,  (uint8_t)(ts >> 8),  (uint8_t)(ts >> 16),  (uint8_t)(ts >> 24)};
  Serial.write(h, 11);
  Serial.write(data, len);
}

// Tâche qui lit le micro en continu et remplit un tampon
void audioTask(void *) {
  static uint8_t b[1024];
  bool was = false;
  for (;;) {
    if (!streaming) { was = false; vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    if (!was) {                                    // jette le vieux son au démarrage
      I2S.readBytes((char *)b, sizeof(b));
      I2S.readBytes((char *)b, sizeof(b));
      was = true;
    }
    size_t n = I2S.readBytes((char *)b, sizeof(b));
    if (n) xStreamBufferSend(audioBuf, b, n, 0);
  }
}

void drainAudio() {
  static uint8_t b[2048];
  size_t n;
  while ((n = xStreamBufferReceive(audioBuf, b, sizeof(b), 0)) > 0) {
    uint32_t ts = (uint64_t)audioBytesSent / 2 * 1000 / SAMPLE_RATE;
    sendPacket('A', b, n, ts);
    audioBytesSent += n;
  }
}

void setup() {
  Serial.setTxBufferSize(16384);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(1000);
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);

  // Micro
  I2S.setPinsPdmRx(42, 41);
  if (!I2S.begin(I2S_MODE_PDM_RX, SAMPLE_RATE,
                 I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) blinkError();
  audioBuf = xStreamBufferCreate(16384, 1);
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, NULL, 2, NULL, 0);

  // Caméra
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
  config.xclk_freq_hz = 24000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size   = FRAMESIZE_HD;       // 1280x720
  config.jpeg_quality = 12;
  config.fb_count     = 2;
  config.fb_location  = CAMERA_FB_IN_PSRAM;
  config.grab_mode    = CAMERA_GRAB_LATEST;
  if (esp_camera_init(&config) != ESP_OK) blinkError();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'S') {
      xStreamBufferReset(audioBuf);
      audioBytesSent = 0;
      startUs = esp_timer_get_time();
      streaming = true;
      digitalWrite(LED_BUILTIN, LOW);
    }
    if (c == 'E') { streaming = false; digitalWrite(LED_BUILTIN, HIGH); }
  }

  if (!streaming) { delay(10); return; }

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { drainAudio(); return; }
  uint32_t ts = (esp_timer_get_time() - startUs) / 1000;

  drainAudio();
  sendPacket('V', fb->buf, fb->len, ts);
  esp_camera_fb_return(fb);
  drainAudio();
}