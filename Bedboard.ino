/*
 * PIR + LDR + MQTT Smart Bed Board with 2 LEDs
 * PIR LED: Turns ON when motion detected
 * LDR LED: Turns ON at 50% brightness for 2 hours when motion + dark
 */

#include <WiFiNINA.h>
#include <ArduinoMqttClient.h>

// -------------------
// WiFi Credentials
// -------------------
char ssid[] = "s22plus";
char pass[] = "test123!";

// -------------------
// MQTT Settings
// -------------------
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* mqtt_client_id = "Bed_Board_12345";

const char* topic_light  = "home/bedroom/light";
const char* topic_motion = "home/bedroom/motion";
const char* topic_status = "home/bedroom/status";

// -------------------
// Pins
// -------------------
const int PIR_PIN = 2;
const int PIR_LED_PIN = 3;     // LED for PIR motion indication
const int LDR_LED_PIN = 5;     // PWM pin for LDR-controlled LED (50% brightness)
const int LDR_PIN = A0;

// -------------------
// Settings
// -------------------
int lightThreshold = 400;      // Adjust based on your room lighting
int ldrLedBrightness = 128;    // 50% brightness (0-255 scale)
unsigned long ldrLedDuration = 7200000;  // 2 hours in milliseconds
int pirLedDuration = 5000;     // PIR LED stays ON for 5 seconds after motion
int checkInterval = 1000;      // Check every 1 second

// -------------------
// Variables
// -------------------
WiFiClient wifiClient;
MqttClient mqttClient(wifiClient);

int pirState = LOW;
bool motionTriggered = false;
unsigned long motionTime = 0;
unsigned long pirLedStartTime = 0;
bool pirLedActive = false;

bool ldrLedActive = false;
unsigned long ldrLedStartTime = 0;
bool monitoringLDR = false;

// -------------------
// WiFi Connection
// -------------------
void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, pass);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("WiFi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// -------------------
// MQTT Reconnect
// -------------------
void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Attempting MQTT connection...");

    if (mqttClient.connect(mqtt_server, mqtt_port)) {
      Serial.println("MQTT Connected!");
      publishMQTT(topic_status, "Bed Board Online");
    } else {
      Serial.print("Failed: ");
      Serial.println(mqttClient.connectError());
      delay(5000);
    }
  }
}

// -------------------
// Publish MQTT Message
// -------------------
void publishMQTT(const char* topic, const char* message) {
  if (mqttClient.beginMessage(topic)) {
    mqttClient.print(message);
    mqttClient.endMessage();
    Serial.print(topic);
    Serial.print(": ");
    Serial.println(message);
  }
}

// -------------------
// Format Time
// -------------------
String formatTime(unsigned long milliseconds) {
  unsigned long seconds = milliseconds / 1000;
  unsigned long hours = seconds / 3600;
  unsigned long minutes = (seconds % 3600) / 60;
  seconds = seconds % 60;
  
  char timeStr[20];
  sprintf(timeStr, "%02lu:%02lu:%02lu", hours, minutes, seconds);
  return String(timeStr);
}

// -------------------
// SETUP
// -------------------
void setup() {
  Serial.begin(9600);
  while (!Serial) {
    ; // wait for serial port
  }

  pinMode(PIR_PIN, INPUT);
  pinMode(PIR_LED_PIN, OUTPUT);
  pinMode(LDR_LED_PIN, OUTPUT);
  
  digitalWrite(PIR_LED_PIN, LOW);      // Start with PIR LED OFF
  analogWrite(LDR_LED_PIN, 0);         // Start with LDR LED OFF
  
  Serial.println("==========================================");
  Serial.println("Smart Bed Board with 2 LEDs");
  Serial.println("==========================================");
  Serial.println("LED 1 (Pin 3): PIR Motion Indicator");
  Serial.println("LED 2 (Pin 5): LDR Night Light (50% for 2hrs)");
  Serial.println("==========================================");

  connectWiFi();
  mqttClient.setId(mqtt_client_id);
  
  Serial.println("System Ready!");
  Serial.println("==========================================");
}

// -------------------
// LOOP
// -------------------
void loop() {
  // Maintain MQTT connection
  if (!mqttClient.connected()) {
    reconnectMQTT();
  }
  mqttClient.poll();

  // Read PIR sensor
  int pirValue = digitalRead(PIR_PIN);
  
  // ====================
  // 1. PIR MOTION DETECTION & LED CONTROL
  // ====================
  if (pirValue == HIGH && pirState == LOW) {
    // New motion detected
    pirState = HIGH;
    motionTriggered = true;
    motionTime = millis();
    monitoringLDR = true;  // Start monitoring LDR
    
    // Turn ON PIR LED
    digitalWrite(PIR_LED_PIN, HIGH);
    pirLedActive = true;
    pirLedStartTime = millis();
    
    Serial.println();
    Serial.println("MOTION DETECTED!");
    Serial.println("PIR LED: ON");
    Serial.println("Starting LDR monitoring...");
    
    publishMQTT(topic_motion, "MOTION_DETECTED");
    publishMQTT(topic_status, "MOTION LED ON");
  }
  
  if (pirValue == LOW && pirState == HIGH) {
    // Motion ended
    pirState = LOW;
    Serial.println("Motion ended");
    publishMQTT(topic_motion, "NO_MOTION");
  }
  
  // Turn OFF PIR LED after 5 seconds
  if (pirLedActive && (millis() - pirLedStartTime >= pirLedDuration)) {
    digitalWrite(PIR_LED_PIN, LOW);
    pirLedActive = false;
    Serial.println("PIR LED: OFF (5s timeout)");
    publishMQTT(topic_status, "MOTION LED OFF");
  }
  
  // ====================
  // 2. LDR MONITORING & LDR LED CONTROL
  // ====================
  if (monitoringLDR) {
    int lightValue = analogRead(LDR_PIN);
    if(lightValue > 100){
      digitalWrite(LDR_LED_PIN, HIGH);
    }else{
      digitalWrite(LDR_LED_PIN, LOW);
    }
    // Publish light value every 10 seconds while monitoring
    static unsigned long lastLightPublish = 0;
    if (millis() - lastLightPublish > 10000) {
      char lightStr[10];
      sprintf(lightStr, "%d", lightValue);
      // publishMQTT(topic_light, lightStr);
      Serial.print("LDR Reading: ");
      Serial.println(lightValue);
      lastLightPublish = millis();
    }
    
    // Check if it's dark enough for LDR LED
    if (lightValue < lightThreshold && !ldrLedActive) {
      // ROOM IS DARK: Turn on LDR LED at 50% brightness
      analogWrite(LDR_LED_PIN, ldrLedBrightness);
      ldrLedActive = true;
      ldrLedStartTime = millis();
      
      Serial.println();
      Serial.println("ROOM IS DARK");
      Serial.println("LDR LED: ON at 50% brightness");
      Serial.println("Timer: 2 hours started");
      
      publishMQTT(topic_status, "LDR_LED_ON_50P_2HOURS");
      publishMQTT(topic_light, "DARK_LED_ACTIVATED");
      
      // Stop monitoring LDR (LED is now on for fixed duration)
      monitoringLDR = false;
    }
    
    // Stop monitoring LDR after 30 seconds if no LDR LED activation
    if (millis() - motionTime > 30000 && !ldrLedActive) {
      monitoringLDR = false;
      Serial.println("LDR monitoring stopped (room was bright)");
      publishMQTT(topic_status, "LDR_MONITORING_STOPPED_BRIGHT");
    }
  }
  
  // ====================
  // 3. LDR LED TIMER MANAGEMENT (2 hours)
  // ====================
  if (ldrLedActive) {
    unsigned long elapsed = millis() - ldrLedStartTime;
    unsigned long remaining = ldrLedDuration - elapsed;
    
    // Display timer every 30 seconds
    static unsigned long lastTimerDisplay = 0;
    if (millis() - lastTimerDisplay > 30000) {
      Serial.print("LDR LED Timer: ");
      Serial.print(formatTime(elapsed));
      Serial.print(" / ");
      Serial.print(formatTime(ldrLedDuration));
      Serial.print(" | Remaining: ");
      Serial.println(formatTime(remaining));
      lastTimerDisplay = millis();
    }
    
    // Check if 2 hours have passed
    if (elapsed >= ldrLedDuration) {
      // Turn off LDR LED
      analogWrite(LDR_LED_PIN, 0);
      ldrLedActive = false;
      
      Serial.println();
      Serial.println("2 HOURS COMPLETE");
      Serial.println("LDR LED: OFF");
      Serial.println("==========================================");
      
      publishMQTT(topic_status, "LDR_LED_OFF_2HOURS_COMPLETE");
      publishMQTT(topic_light, "LED_TIMER_COMPLETE");
    }
    
    // If new motion detected while LDR LED is on, reset timer
    if (motionTriggered && pirValue == HIGH) {
      ldrLedStartTime = millis();  // Reset timer to start fresh 2 hours
      motionTriggered = false;     // Reset flag
      Serial.println("LDR LED timer reset by new motion");
      publishMQTT(topic_status, "LDR_TIMER_RESET_BY_MOTION");
    }
  }
  
  // ====================
  // 4. DISPLAY STATUS
  // ====================
  static unsigned long lastStatusDisplay = 0;
  if (millis() - lastStatusDisplay > 5000) {
    int lightValue = analogRead(LDR_PIN);
    
    Serial.print("Status: ");
    Serial.print("PIR=");
    Serial.print(pirValue);
    Serial.print(" | LDR=");
    Serial.print(lightValue);
    Serial.print(" | PIR_LED=");
    Serial.print(pirLedActive ? "ON" : "OFF");
    Serial.print(" | LDR_LED=");
    Serial.print(ldrLedActive ? "ON(50%)" : "OFF");
    
    if (ldrLedActive) {
      unsigned long remaining = ldrLedDuration - (millis() - ldrLedStartTime);
      Serial.print(" | LDR Time left: ");
      Serial.print(formatTime(remaining));
    }
    
    if (monitoringLDR) {
      Serial.print(" | Monitoring LDR");
    }
    
    Serial.println();
    lastStatusDisplay = millis();
  }
  
  delay(checkInterval);
}