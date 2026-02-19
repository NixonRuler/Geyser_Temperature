/**
 * =============================================================================
 * Geyser Temperature Monitor - Non-Blocking IoT Implementation
 * =============================================================================
 * 
 * Hardware: ESP8266 with NTC Thermistor
 * Purpose:  Monitor geyser temperature and publish via MQTT
 * 
 * Features:
 * - Non-blocking WiFi connection management
 * - Non-blocking MQTT reconnection
 * - Non-blocking temperature sampling with averaging
 * - Steinhart-Hart thermistor calculation
 * 
 * Author: NixonRuler
 * License: MIT
 * 
 * IMPORTANT: Create secrets.h from secrets.h.template and add your credentials
 * =============================================================================
 */

// ============================================================================
// INCLUDES
// ============================================================================

#include <Arduino.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>
#include <math.h>

// Conditional compilation for ESP8266 or ESP32
#ifdef ESP8266
  #include <ESP8266WiFi.h>
#else
  #include <WiFi.h>
#endif

// Load sensitive configuration from secrets.h
// IMPORTANT: Copy secrets.h.template to secrets.h and fill in your values
#include "secrets.h"

// ============================================================================
// HARDWARE CONFIGURATION (from secrets.h)
// ============================================================================

// Thermistor pin (Analog input) - defined in secrets.h or use default
#ifndef THERMISTOR_PIN
#define THERMISTOR_PIN A0
#endif

// ============================================================================
// NETWORK CONFIGURATION (loaded from secrets.h)
// ============================================================================

// WiFi credentials are loaded from secrets.h
// Static IP configuration (optional - loaded from secrets.h)
#ifdef USE_STATIC_IP
IPAddress local_IP(LOCAL_IP);
IPAddress gateway(GATEWAY);
IPAddress subnet(SUBNET);
IPAddress primaryDNS(PRIMARY_DNS);
IPAddress secondaryDNS(SECONDARY_DNS);
#endif

// MQTT configuration loaded from secrets.h

// MQTT Topics loaded from secrets.h

// ============================================================================
// GLOBAL VARIABLES
// ============================================================================

// WiFi and MQTT clients
WiFiClient   wifiClient;
PubSubClient mqttClient(wifiClient);

// State machines
enum WiFiState_t {
  WIFI_STATE_DISCONNECTED,
  WIFI_STATE_CONNECTING,
  WIFI_STATE_CONNECTED,
  WIFI_STATE_FAILED
};

enum MqttState_t {
  MQTT_STATE_DISCONNECTED,
  MQTT_STATE_CONNECTING,
  MQTT_STATE_CONNECTED,
  MQTT_STATE_FAILED
};

// Current system states
static WiFiState_t  wifiState  = WIFI_STATE_DISCONNECTED;
static MqttState_t  mqttState  = MQTT_STATE_DISCONNECTED;

// Timing variables (using unsigned long for millis())
static uint32_t lastWifiAttempt    = 0;
static uint32_t lastMqttAttempt    = 0;
static uint32_t lastTempSample     = 0;
static uint32_t lastTempPublish    = 0;

// Temperature data
static int     samples[NUM_SAMPLES];
static uint8_t sampleIndex = 0;
static bool    samplingComplete = false;
static float   currentTemperature = 0.0;

// Message buffer for MQTT
static char msgBuffer[20];

// ============================================================================
// FUNCTION PROTOTYPES
// ============================================================================

void  initOTA(void);
void  handleOTA(void);
float calculateTemperature(uint16_t adcValue);
void  publishTemperature(void);

// ============================================================================
// SETUP
// ============================================================================

void setup() {
  // Initialize serial communication for debugging
  Serial.begin(9600);
  
  // Set external analog reference if available (improves accuracy)
  analogReference(EXTERNAL);
  
  // Initialize ADC pin
  pinMode(THERMISTOR_PIN, INPUT);
  
  // Configure static IP (optional - loaded from secrets.h)
  #ifdef USE_STATIC_IP
  if (!WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS)) {
    Serial.println("[WiFi] Static IP configuration failed");
  }
  #endif
  
  // Initialize MQTT server
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  
  // Initialize OTA (Over-The-Air) firmware updates
  initOTA();
  
  Serial.println("[Setup] Geyser Temperature Monitor initialized");
  Serial.println("[Setup] Waiting for WiFi connection...");
}

// ============================================================================
// OTA (OVER-THE-AIR) FUNCTIONS
// ============================================================================

/**
 * Initialize Arduino OTA for wireless firmware updates
 * Must be called after WiFi is connected
 */
void initOTA() {
  // Set hostname for OTA identification
  ArduinoOTA.setHostname(MQTT_CLIENT_ID);
  
  // Optional: Set OTA password for security
  #ifdef OTA_PASSWORD
  ArduinoOTA.setPassword(OTA_PASSWORD);
  #endif
  
  // Define OTA callback handlers
  ArduinoOTA.onStart([]() {
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH) {
      type = "sketch";
    } else {
      type = "filesystem";
    }
    Serial.println("[OTA] Update started: " + type);
  });
  
  ArduinoOTA.onEnd([]() {
    Serial.println("\n[OTA] Update complete");
  });
  
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("[OTA] Progress: %u%%\r", (progress / (total / 100)));
  });
  
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("[OTA] Error[%u]: ", error);
    switch (error) {
      case OTA_AUTH_ERROR:    Serial.println("Auth Failed"); break;
      case OTA_BEGIN_ERROR:   Serial.println("Begin Failed"); break;
      case OTA_CONNECT_ERROR: Serial.println("Connect Failed"); break;
      case OTA_RECEIVE_ERROR: Serial.println("Receive Failed"); break;
      case OTA_END_ERROR:     Serial.println("End Failed"); break;
      default:                Serial.println("Unknown Error"); break;
    }
  });
  
  // Start OTA server
  ArduinoOTA.begin();
  Serial.println("[OTA] initialized - ready for updates");
}

/**
 * Handle OTA updates - call this in main loop
 * This is non-blocking when no update is in progress
 */
void handleOTA() {
  // ArduinoOTA.handle() processes OTA requests
  // It's non-blocking when not actively updating
  ArduinoOTA.handle();
}

// ============================================================================
// MAIN LOOP - NON-BLOCKING STATE MACHINE
// ============================================================================

void loop() {
  // Get current time once to avoid multiple millis() calls
  const uint32_t currentTime = millis();
  
  // Handle OTA updates (non-blocking - only active during updates)
  handleOTA();
  
  // =========================================================================
  // WIFI STATE MACHINE
  // =========================================================================
  
  switch (wifiState) {
    case WIFI_STATE_DISCONNECTED:
      // Start connection attempt
      if (currentTime - lastWifiAttempt >= WIFI_RETRY_MS) {
        Serial.println("[WiFi] Starting connection...");
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        wifiState = WIFI_STATE_CONNECTING;
        lastWifiAttempt = currentTime;
      }
      break;
      
    case WIFI_STATE_CONNECTING:
      // Check connection status without blocking
      if (WiFi.status() == WL_CONNECTED) {
        wifiState = WIFI_STATE_CONNECTED;
        Serial.print("[WiFi] Connected! IP: ");
        Serial.println(WiFi.localIP());
      } else if (currentTime - lastWifiAttempt >= WIFI_TIMEOUT_MS) {
        // Timeout - try again
        wifiState = WIFI_STATE_DISCONNECTED;
        Serial.println("[WiFi] Connection timeout");
      }
      break;
      
    case WIFI_STATE_CONNECTED:
      // Monitor for disconnection
      if (WiFi.status() != WL_CONNECTED) {
        wifiState = WIFI_STATE_DISCONNECTED;
        mqttState = MQTT_STATE_DISCONNECTED;  // Reset MQTT on WiFi loss
        Serial.println("[WiFi] Connection lost");
      }
      break;
      
    case WIFI_STATE_FAILED:
      // Attempt recovery after timeout
      if (currentTime - lastWifiAttempt >= WIFI_RETRY_MS) {
        wifiState = WIFI_STATE_DISCONNECTED;
        lastWifiAttempt = currentTime;
      }
      break;
  }
  
  // =========================================================================
  // MQTT STATE MACHINE
  // =========================================================================
  
  switch (mqttState) {
    case MQTT_STATE_DISCONNECTED:
      // Only attempt if WiFi is connected
      if (wifiState == WIFI_STATE_CONNECTED) {
        if (currentTime - lastMqttAttempt >= MQTT_RETRY_MS) {
          Serial.println("[MQTT] Starting connection...");
          mqttState = MQTT_STATE_CONNECTING;
          lastMqttAttempt = currentTime;
        }
      }
      break;
      
    case MQTT_STATE_CONNECTING:
      // Attempt MQTT connection
      if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
        mqttState = MQTT_STATE_CONNECTED;
        Serial.println("[MQTT] Connected successfully");
      } else if (currentTime - lastMqttAttempt >= MQTT_RETRY_MS) {
        // Retry timeout
        mqttState = MQTT_STATE_DISCONNECTED;
        Serial.print("[MQTT] Connection failed, state: ");
        Serial.println(mqttClient.state());
      }
      break;
      
    case MQTT_STATE_CONNECTED:
      // Maintain connection
      if (!mqttClient.connected()) {
        mqttState = MQTT_STATE_DISCONNECTED;
        Serial.println("[MQTT] Connection lost");
      }
      // Process MQTT messages (non-blocking)
      mqttClient.loop();
      break;
      
    case MQTT_STATE_FAILED:
      if (currentTime - lastMqttAttempt >= MQTT_RETRY_MS) {
        mqttState = MQTT_STATE_DISCONNECTED;
        lastMqttAttempt = currentTime;
      }
      break;
  }
  
  // =========================================================================
  // TEMPERATURE SAMPLING (Non-blocking)
  // =========================================================================
  
  if (wifiState == WIFI_STATE_CONNECTED && mqttState == MQTT_STATE_CONNECTED) {
    
    // Collect samples over time (non-blocking)
    if (!samplingComplete && currentTime - lastTempSample >= SAMPLE_DELAY_MS) {
      samples[sampleIndex] = analogRead(THERMISTOR_PIN);
      sampleIndex++;
      lastTempSample = currentTime;
      
      // Check if we have all samples
      if (sampleIndex >= NUM_SAMPLES) {
        samplingComplete = true;
      }
    }
    
    // Process samples and calculate temperature
    if (samplingComplete) {
      // Calculate average of all samples
      uint32_t sum = 0;
      for (uint8_t i = 0; i < NUM_SAMPLES; i++) {
        sum += samples[i];
      }
      float average = sum / NUM_SAMPLES;
      
      // Calculate temperature using Steinhart-Hart equation
      currentTemperature = calculateTemperature((uint16_t)average);
      
      // Reset for next sampling cycle
      sampleIndex = 0;
      samplingComplete = false;
      
      // Debug output
      Serial.print("[Temp] Current: ");
      Serial.print(currentTemperature);
      Serial.println(" °C");
    }
    
    // Publish temperature at regular intervals
    if (currentTime - lastTempPublish >= PUBLISH_INTERVAL_MS) {
      if (samplingComplete || sampleIndex == 0) {
        publishTemperature();
        lastTempPublish = currentTime;
      }
    }
  }
}

// ============================================================================
// TEMPERATURE CALCULATION - Steinhart-Hart Equation
// ============================================================================

/**
 * Converts ADC reading to temperature using the Steinhart-Hart equation
 * 
 * The Steinhart-Hart equation is:
 *   1/T = 1/T0 + (1/B) * ln(R/R0)
 * 
 * Where:
 *   T  = Temperature in Kelvin
 *   T0 = Nominal temperature (25°C = 298.15K)
 *   B  = Beta coefficient
 *   R  = Measured resistance
 *   R0 = Nominal resistance
 * 
 * @param adcValue - Raw ADC reading (0-1023)
 * @return Temperature in Celsius
 */
float calculateTemperature(uint16_t adcValue) {
  // Avoid division by zero
  if (adcValue == 0) {
    return -273.15;  // Absolute zero (error indicator)
  }
  
  // Calculate thermistor resistance from voltage divider
  // R_therm = R_series * (V_adc / (1023 - V_adc))
  float resistance = SERIES_RESISTOR * ((1023.0 / adcValue) - 1.0);
  
  // Apply Steinhart-Hart equation
  // 1/T = 1/T0 + (1/B) * ln(R/R0)
  float steinhart = resistance / THERMISTOR_NOMINAL;
  steinhart = log(steinhart);                    // ln(R/R0)
  steinhart /= B_COEFFICIENT;                    // (1/B) * ln(R/R0)
  steinhart += 1.0 / (TEMPERATURE_NOMINAL + 273.15);  // + (1/T0)
  steinhart = 1.0 / steinhart;                   // Invert to get T
  steinhart -= 273.15;                           // Convert to Celsius
  
  return steinhart;
}

// ============================================================================
// MQTT PUBLISHING
// ============================================================================

/**
 * Publishes current temperature reading to MQTT broker
 */
void publishTemperature() {
  // Format temperature string with 2 decimal places
  dtostrf(currentTemperature, 5, 2, msgBuffer);
  
  // Publish to topic
  if (mqttClient.publish(TOPIC_TEMPERATURE, msgBuffer)) {
    Serial.print("[MQTT] Published temperature: ");
    Serial.println(msgBuffer);
  } else {
    Serial.println("[MQTT] Publish failed");
  }
}
