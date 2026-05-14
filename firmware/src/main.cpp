#include <Arduino.h>

// GPIO 2 is the built-in LED on most ESP32 devkit boards.
// Define it explicitly since LED_BUILTIN is not always provided by the framework.
#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  delay(500);
  Serial.println("[boot] esp32_usage_monitor skeleton");
}

void loop() {
  digitalWrite(LED_BUILTIN, HIGH);
  delay(500);
  digitalWrite(LED_BUILTIN, LOW);
  delay(500);
  Serial.println("[tick]");
}
