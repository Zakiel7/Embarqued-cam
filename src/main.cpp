#include <ESP_I2S.h>

I2SClass I2S;
const int SAMPLE_RATE = 16000;   // idéal pour Whisper
bool recording = false;
uint8_t buf[1024];

void setup() {
  Serial.begin(115200);                    // ignoré en USB natif
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);         // LED éteinte (active à l'état bas)

  I2S.setPinsPdmRx(42, 41);                // CLK = GPIO42, DATA = GPIO41
  if (!I2S.begin(I2S_MODE_PDM_RX, SAMPLE_RATE,
                 I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    while (true) {                         // erreur micro : LED clignote
      digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
      delay(200);
    }
  }
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'S') { recording = true;  digitalWrite(LED_BUILTIN, LOW);  }
    if (c == 'E') { recording = false; digitalWrite(LED_BUILTIN, HIGH); }
  }

  if (recording) {
    size_t n = I2S.readBytes((char*)buf, sizeof(buf));
    if (n > 0) Serial.write(buf, n);       // PCM brut 16 bits mono
  } else {
    delay(5);
  }
}