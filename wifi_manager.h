#pragma once

#include <WiFi.h>
#include "secrets.h"

extern String dynamic_fb2_ssid;
extern String dynamic_fb2_pass;
extern int current_network_type;

extern void blinkLED(int times, int delayMs);

void setupWiFi() {
  WiFi.mode(WIFI_STA);
  int attempts = 0;

  // Try 1: Dynamic Fallback (Priority)
  if (dynamic_fb2_ssid.length() > 0) {
    WiFi.begin(dynamic_fb2_ssid.c_str(), dynamic_fb2_pass.c_str());
    while (WiFi.status() != WL_CONNECTED && attempts < 15) {
      delay(500);
      attempts++;
    }
    if (WiFi.status() == WL_CONNECTED)
      current_network_type = 1;
  }

  // Try 2: Hotspot
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    WiFi.begin(hotspot_ssid, hotspot_pass);
    attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 15) {
      delay(500);
      attempts++;
    }
    if (WiFi.status() == WL_CONNECTED)
      current_network_type = 2;
  }

  // Try 3: Hardcoded Fallback
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    if (strlen(fallback_pass) == 0)
      WiFi.begin(fallback_ssid);
    else
      WiFi.begin(fallback_ssid, fallback_pass);
    attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 15) {
      delay(500);
      attempts++;
    }
    if (WiFi.status() == WL_CONNECTED)
      current_network_type = 3;
  }

  if (WiFi.status() == WL_CONNECTED) {
    blinkLED(current_network_type, 150);
  } else {
    blinkLED(4, 100); // Failed all 3
  }
}

void handleWiFiStatusButton(int buttonPin) {
  static unsigned long last_btn_check = 0;
  static bool last_btn_state = HIGH;
  static unsigned long btn_press_time = 0;
  static bool btn_is_pressed = false;

  if (millis() - last_btn_check > 50) {
    bool state = digitalRead(buttonPin);

    if (state == LOW && last_btn_state == HIGH) {
      btn_press_time = millis();
      btn_is_pressed = true;
    } else if (state == HIGH && last_btn_state == LOW) {
      if (btn_is_pressed) {
        if (millis() - btn_press_time < 3000) {
          if (current_network_type > 0)
            blinkLED(current_network_type, 150);
        }
        btn_is_pressed = false;
      }
    } else if (state == LOW && btn_is_pressed) {
      if (millis() - btn_press_time >= 3000) {
        btn_is_pressed = false; // Prevent triggering if held for a long time
      }
    }

    last_btn_state = state;
    last_btn_check = millis();
  }
}
