#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
// #include <ESP32Servo.h>
#include "secrets.h"

String dynamic_fb2_ssid = "";
String dynamic_fb2_pass = "";

WebServer server(80);
Preferences prefs;

const int LED_PIN = 2;
const int KETTLE_PIN = 4;
const int SERVO_PIN = 18;

// Servo pourServo;

int current_network_type = 0; // 1=Dynamic, 2=Hotspot, 3=Fallback

bool is_running = false;
String current_recipe_name = "";
std::vector<int> current_sequence;
int current_step_index = 0;
unsigned long step_start_time = 0;
bool current_relay_state = false;

void blinkLED(int times, int delayMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(delayMs);
    digitalWrite(LED_PIN, LOW);
    if (i < times - 1)
      delay(delayMs);
  }
}

void setupWiFi() {
  pinMode(LED_PIN, OUTPUT);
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

void stopSequence() {
  is_running = false;
  current_relay_state = false;
  digitalWrite(KETTLE_PIN, LOW);
  current_sequence.clear();
}

void setupEndpoints() {
  server.on("/", HTTP_GET, []() {
    File file = LittleFS.open("/index.html", "r");
    if (!file) {
      server.send(404, "text/plain", "Missing index.html");
      return;
    }
    server.streamFile(file, "text/html");
    file.close();
  });

  server.on("/debug", HTTP_GET, []() {
    File file = LittleFS.open("/debug.html", "r");
    if (!file) {
      server.send(404, "text/plain", "Missing debug.html");
      return;
    }
    server.streamFile(file, "text/html");
    file.close();
  });

  // Hardware Pin Tester Endpoint
  server.on("/api/debug/pin", HTTP_POST, []() {
    if (server.hasArg("plain")) {
      JsonDocument doc;
      deserializeJson(doc, server.arg("plain"));
      int target_pin = doc["pin"].as<int>();
      int state = doc["state"].as<int>();

      pinMode(target_pin, OUTPUT);
      digitalWrite(target_pin, state);
      server.send(200, "text/plain", "Pin updated");
    }
  });

  // Save Configurable Fallback Network
  server.on("/api/debug/config", HTTP_POST, []() {
    if (server.hasArg("plain")) {
      JsonDocument doc;
      deserializeJson(doc, server.arg("plain"));
      dynamic_fb2_ssid = doc["ssid"].as<String>();
      dynamic_fb2_pass = doc["pass"].as<String>();

      prefs.putString("fb2_ssid", dynamic_fb2_ssid);
      prefs.putString("fb2_pass", dynamic_fb2_pass);
      server.send(200, "text/plain", "Saved");
    }
  });

  server.on("/api/status", HTTP_GET, []() {
    JsonDocument doc;
    doc["running"] = is_running;
    if (is_running) {
      doc["name"] = current_recipe_name;
      doc["step"] = current_step_index;
      doc["time_left"] = (current_sequence[current_step_index] * 1000) -
                         (millis() - step_start_time);
      doc["total_steps"] = current_sequence.size();
      doc["relay"] = current_relay_state;
    }
    String response;
    serializeJson(doc, response);
    server.send(200, "application/json", response);
  });

  server.on("/api/recipes", HTTP_GET, []() {
    if (LittleFS.exists("/recipes.json")) {
      File file = LittleFS.open("/recipes.json", "r");
      if (file) {
        server.streamFile(file, "application/json");
        file.close();
        return;
      }
    }
    server.send(200, "application/json", "[]");
  });

  server.on("/api/recipes", HTTP_POST, []() {
    if (server.hasArg("plain")) {
      File file = LittleFS.open("/recipes.json", "w");
      if (file) {
        file.print(server.arg("plain"));
        file.close();
        server.send(200, "text/plain", "Saved to FS");
      } else {
        server.send(500, "text/plain", "Failed to open recipes.json");
      }
    } else {
      server.send(400, "text/plain", "Missing payload");
    }
  });

  server.on("/api/run", HTTP_POST, []() {
    if (server.hasArg("plain")) {
      JsonDocument doc;
      deserializeJson(doc, server.arg("plain"));
      stopSequence();
      current_recipe_name = doc["name"].as<String>();
      JsonArray seq = doc["seq"].as<JsonArray>();
      for (JsonVariant v : seq) {
        int t = v.as<int>();
        if (t < 2)
          t = 2;
        current_sequence.push_back(t);
      }
      if (current_sequence.size() > 0) {
        is_running = true;
        current_step_index = 0;
        current_relay_state = true;
        digitalWrite(KETTLE_PIN, HIGH);
        step_start_time = millis();
      }
      server.send(200, "text/plain", "Started");
    }
  });

  server.on("/api/stop", HTTP_POST, []() {
    stopSequence();
    server.send(200, "text/plain", "Stopped");
  });

  server.on("/api/debug/info", HTTP_GET, []() {
    JsonDocument doc;
    doc["ssid"] = WiFi.SSID();
    doc["ip"] = WiFi.localIP().toString();
    doc["rssi"] = WiFi.RSSI();
    doc["heap"] = ESP.getFreeHeap();
    doc["uptime"] = millis();
    doc["fs_total"] = LittleFS.totalBytes();
    doc["fs_used"] = LittleFS.usedBytes();
    doc["sketch_size"] = ESP.getSketchSize();
    doc["sketch_free"] = ESP.getFreeSketchSpace();
    doc["chip_model"] = ESP.getChipModel();
    doc["cores"] = ESP.getChipCores();
    doc["cpu_freq"] = ESP.getCpuFreqMHz();
    doc["mac"] = WiFi.macAddress();
    doc["sdk"] = ESP.getSdkVersion();

    String response;
    serializeJson(doc, response);
    server.send(200, "application/json", response);
  });

  server.on("/api/debug/reboot", HTTP_POST, []() {
    server.send(200, "text/plain", "Rebooting...");
    delay(500);
    ESP.restart();
  });

  server.on("/api/debug/servo", HTTP_POST, []() {
    if (server.hasArg("plain")) {
      JsonDocument doc;
      deserializeJson(doc, server.arg("plain"));
      int angle = constrain(doc["angle"].as<int>(), 0, 180);
      // pourServo.write(angle);
      server.send(200, "text/plain", "Servo set (dummy)");
    }
  });
}

void setup() {
  Serial.begin(115200);
  pinMode(KETTLE_PIN, OUTPUT);
  digitalWrite(KETTLE_PIN, LOW);
  pinMode(BOOT_PIN, INPUT_PULLUP);
  // pourServo.attach(SERVO_PIN, 500, 2400);
  // pourServo.write(0);

  LittleFS.begin(true);
  prefs.begin("cook_app", false);

  // Load custom Fallback 2 from flash memory
  dynamic_fb2_ssid = prefs.getString("fb2_ssid", "");
  dynamic_fb2_pass = prefs.getString("fb2_pass", "");

  setupWiFi();

  if (MDNS.begin("kettle")) {
    Serial.println("mDNS responder started: http://kettle.local");
  }

  setupEndpoints();
  server.begin();
}

void loop() {
  server.handleClient();

  static unsigned long last_btn_check = 0;
  static bool last_btn_state = HIGH;
  static unsigned long btn_press_time = 0;
  static bool btn_is_pressed = false;

  if (millis() - last_btn_check > 50) {
    bool state = digitalRead(BOOT_PIN);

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
        btn_is_pressed = false;
        prefs.putString("fb2_ssid", "");
        prefs.putString("fb2_pass", "");
        blinkLED(3, 50);
        delay(500);
        ESP.restart();
      }
    }

    last_btn_state = state;
    last_btn_check = millis();
  }

  if (is_running) {
    unsigned long current_time = millis();
    int current_duration = current_sequence[current_step_index] * 1000;
    if (current_time - step_start_time >= current_duration) {
      current_step_index++;
      if (current_step_index >= current_sequence.size()) {
        stopSequence();
      } else {
        current_relay_state = !current_relay_state;
        digitalWrite(KETTLE_PIN, current_relay_state ? HIGH : LOW);
        step_start_time = current_time;
      }
    }
  }
}