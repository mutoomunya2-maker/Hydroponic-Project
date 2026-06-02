/**
 * Intelligent Hydroponics Controller (ESP32)
 * 
 * Hardware Layout:
 * - ESP32 Development Board
 * - pH-4502C Electrode Board (GPIO 34 / ADC1_CH6) - PO analog output, 0-3.3V range
 * - Analog Water Level Sensor (GPIO 35 / ADC1_CH7) - Powered at 3.3V
 * - TMT600 Analog Light Sensor (GPIO 32 / ADC1_CH4) - Ambient light phototransistor
 * - DHT22 Temperature & Humidity (GPIO 23)
 * - I2C LCD 16x2 Display (GPIO 21 SDA / GPIO 22 SCL) - PCF8574 backpack
 * - 2-Channel Relay Module:
 *   - Relay 1: Water Level Pump (GPIO 18)
 *   - Relay 2: pH Correction / Nutrients Pump (GPIO 17)
 * 
 * Required Arduino Libraries:
 * - HTTPClient (built-in ESP32)
 * - ArduinoJson (by Benoit Blanchon)
 * - DHT sensor library (by Adafruit)
 * - Adafruit Unified Sensor (by Adafruit)
 * - LiquidCrystal_I2C (by Frank de Brabander)
 * - Wire (built-in)
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// --- FUNCTION PROTOTYPES ---
void setup();
void loop();
void mqttCallback(char* topic, byte* payload, unsigned int length);
void reconnectMQTT();
void setupWifi();
void readSensors();
void updateLCD();
void executeControlLogic();
void publishTelemetry();
void sendAlert(const char* message);

// --- PIN DEFINITIONS ---
#define PIN_PH_SENSOR      34   // ADC1_CH6 (pH-4502C PO pin)
#define PIN_WATER_LEVEL    35   // ADC1_CH7
#define PIN_LIGHT_SENSOR   32   // ADC1_CH4 (TMT600 analog out)
#define PIN_DHT            23   // DHT22 data pin
#define PIN_RELAY_WATER    18   // GPIO for water level pump (Relay 1)
// I2C LCD uses default ESP32 I2C pins: SDA = GPIO 21, SCL = GPIO 22
// --- NUTRIENTS / pH PUMP DEFINITION ---
#define PIN_RELAY_PH       17   // GPIO for pH correction / nutrients pump (Relay 2)

// --- DHT CONFIGURATION ---
#define DHTTYPE DHT22
DHT dht(PIN_DHT, DHTTYPE);

// --- LCD CONFIGURATION ---
// Most PCF8574 backpacks use address 0x27. Some use 0x3F.
// Run an I2C scanner sketch to confirm your address.
#define LCD_I2C_ADDR 0x27
#define LCD_COLS     16
#define LCD_ROWS     2
LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLS, LCD_ROWS);

// --- NETWORK CONFIGURATION ---
const char* ssid = "/..";
const char* password = "1234abcd";

// MQTT Configuration
const char* mqtt_server = "192.168.137.1";
const int mqtt_port = 1883;
const char* topic_telemetry = "hydroponics/telemetry";
const char* topic_commands = "hydroponics/commands";

WiFiClient espClient;
PubSubClient mqttClient(espClient);


// --- CALIBRATION & SYSTEM SETPOINTS ---
// pH calibration parameters (voltage to pH)
// Standard glass probe outputs ~2.5V (or 1.65V level-shifted) at pH 7
// Modify these values based on actual calibration tests
float ph_cal_offset = 0.00; // Offset adjustment
float ph_voltage_7 = 1.65;  // ADC voltage reading at pH 7 (2.5V divided to fit 3.3V range)
float ph_voltage_4 = 2.03;  // ADC voltage reading at pH 4 (higher voltage if using inverting amp, check board spec)
// If the pH board is a standard gravity module, voltage decreases as pH increases:
// Slope = (pH_7 - pH_4) / (V_7 - V_4) = (7 - 4) / (V_7 - V_4)
float ph_slope = -5.7;      // Default slope for standard analog pH boards

// Water Level calibration parameters
int water_adc_dry = 0;      // ADC value when sensor is dry
int water_adc_wet = 2800;   // ADC value when sensor is fully submerged to nominal depth

// Light calibration parameters
int light_adc_dark = 0;     // ADC in pitch black
int light_adc_bright = 4095;// ADC in full sunlight

// Default Setpoints
float setpoint_ph_min = 5.5;
float setpoint_ph_max = 6.5;

// Dosing Configuration
unsigned long dose_pulse_duration = 2000;   // Pump run time in milliseconds per dosing event
unsigned long mixing_cooldown_time = 300000; // Cooldown period in milliseconds (5 minutes)

// --- SYSTEM STATES ---
float current_ph = 7.0;
float current_water_level = 50.0; // percentage (0 - 100)
float current_light = 0.0;       // percentage (0 - 100)
float current_temp = 25.0;
float current_humidity = 50.0;

bool ph_pump_state = false;
bool water_pump_state = false;

// Autonomous Control Flags
bool manual_override = false;
unsigned long last_dose_time = 0;
unsigned long last_telemetry_time = 0;
const unsigned long telemetry_interval = 15000; // Send telemetry every 15 seconds

// LCD Display Timing
unsigned long last_lcd_update = 0;
const unsigned long lcd_update_interval = 1000; // Refresh LCD every 1 second
unsigned long last_lcd_page_switch = 0;
const unsigned long lcd_page_interval = 3000;    // Switch display page every 3 seconds
int lcd_page = 0; // 0 = pH & Temp, 1 = Humidity & Water & Light

// Helper function to smooth analog readings
int readAnalogAverage(int pin, int samples = 20) {
  long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(pin);
    delay(5);
  }
  return sum / samples;
}

// --- MQTT CALLBACK ---
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");
  
  StaticJsonDocument<256> doc;
  DeserializationError error = deserializeJson(doc, payload, length);
  
  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    return;
  }
  
  if (strcmp(topic, topic_commands) == 0) {
    if (doc.containsKey("target_ph_min")) {
      setpoint_ph_min = doc["target_ph_min"];
    }
    if (doc.containsKey("target_ph_max")) {
      setpoint_ph_max = doc["target_ph_max"];
    }
    Serial.print("Updated Setpoints via ML -> Min: ");
    Serial.print(setpoint_ph_min);
    Serial.print(", Max: ");
    Serial.println(setpoint_ph_max);
  }
}

// --- MQTT RECONNECT ---
void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Attempting MQTT connection...");
    String clientId = "ESP32Client-";
    clientId += String(random(0xffff), HEX);
    
    if (mqttClient.connect(clientId.c_str())) {
      Serial.println("connected to MQTT broker");
      mqttClient.subscribe(topic_commands);
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

// --- SETUP ---
void setup() {
  Serial.begin(115200);
  
  // Set ADC resolution (12-bit, 0-4095 range) and attenuation for 3.3V range
  analogReadResolution(12);
  
  // Configure Relays (Outputs)
  // We assume ACTIVE HIGH relays (HIGH = Relay ON). Modify to inverted logic if active LOW.
  pinMode(PIN_RELAY_PH, OUTPUT);
  pinMode(PIN_RELAY_WATER, OUTPUT);
  
  // Initialize actuators to OFF state
  digitalWrite(PIN_RELAY_PH, LOW);
  digitalWrite(PIN_RELAY_WATER, LOW);
  
  // Initialize sensors
  dht.begin();
  
  // Initialize I2C LCD
  Wire.begin(21, 22); // SDA = GPIO 21, SCL = GPIO 22
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Hydroponics Ctrl");
  lcd.setCursor(0, 1);
  lcd.print("Initializing...");
  
  // Configure Wi-Fi and MQTT
  setupWifi();
  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setCallback(mqttCallback);
  
  // Show IP address on LCD briefly
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Connected!");
  lcd.setCursor(0, 1);
  lcd.print(WiFi.localIP());
  delay(2000);
  
  Serial.println("System initialized. Awaiting network connection...");
}

// --- WI-FI CONNECTION ---
void setupWifi() {
  delay(10);
  Serial.print("\nConnecting to SSID: ");
  Serial.println(ssid);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    attempts++;
    if (attempts > 30) { // If it takes too long, restart the chip
      Serial.println("\nWi-Fi connection failed. Restarting...");
      ESP.restart();
    }
  }
  
  Serial.println("\nWi-Fi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// --- SENSOR ACQUISITION ---
void readSensors() {
  // 1. Read pH Sensor (pH-4502C PO pin)
  int raw_ph = readAnalogAverage(PIN_PH_SENSOR);
  // Convert 12-bit ADC value (0-4095) to voltage (0 - 3.3V)
  float ph_voltage = (raw_ph / 4095.0) * 3.3;
  // Calculate pH using linear calibration curve: y = mx + c
  // pH = 7.0 + (V_neutral - V) * Slope
  // For standard gravity probes, voltage drops as pH goes up
  current_ph = 7.0 + ((ph_voltage_7 - ph_voltage) * ph_slope) + ph_cal_offset;
  // Bound check pH values to realistic range
  if (current_ph < 0.0) current_ph = 0.0;
  if (current_ph > 14.0) current_ph = 14.0;

  // 2. Read Water Level Sensor (Resistive depth sensor)
  int raw_water = readAnalogAverage(PIN_WATER_LEVEL);
  // Scale raw ADC to percentage based on dry/wet calibration points
  current_water_level = map(raw_water, water_adc_dry, water_adc_wet, 0, 100);
  current_water_level = constrain(current_water_level, 0.0, 100.0);

  // 3. Read TMT600 Ambient Light Sensor (Analog output)
  int raw_light = readAnalogAverage(PIN_LIGHT_SENSOR);
  // Scale raw ADC to 0-100% relative brightness
  current_light = map(raw_light, light_adc_dark, light_adc_bright, 0, 100);
  current_light = constrain(current_light, 0.0, 100.0);

  // 4. Read DHT22 Temperature & Humidity
  float temp_read = dht.readTemperature();
  float hum_read = dht.readHumidity();
  
  if (!isnan(temp_read)) {
    current_temp = temp_read;
  }
  if (!isnan(hum_read)) {
    current_humidity = hum_read;
  }
}

// --- LCD DISPLAY UPDATE ---
void updateLCD() {
  unsigned long now = millis();
  
  // Switch pages periodically
  if (now - last_lcd_page_switch >= lcd_page_interval) {
    last_lcd_page_switch = now;
    lcd_page = (lcd_page + 1) % 3; // Cycle through 3 pages
    lcd.clear();
  }
  
  // Only refresh text at the set interval to prevent flicker
  if (now - last_lcd_update >= lcd_update_interval) {
    last_lcd_update = now;
    
    switch (lcd_page) {
      case 0:
        // Page 1: pH and Temperature
        // Line 1: "pH: 6.12"
        lcd.setCursor(0, 0);
        lcd.print("pH: ");
        lcd.print(current_ph, 2);
        lcd.print("      "); // Clear trailing chars
        
        // Line 2: "Temp: 24.3 C"
        lcd.setCursor(0, 1);
        lcd.print("Temp: ");
        lcd.print(current_temp, 1);
        lcd.print((char)223); // Degree symbol
        lcd.print("C    ");
        break;
        
      case 1:
        // Page 2: Humidity and Water Level
        // Line 1: "Humidity: 62.0%"
        lcd.setCursor(0, 0);
        lcd.print("Humidity:");
        lcd.print(current_humidity, 1);
        lcd.print("%  ");
        
        // Line 2: "Water Lv: 78.0%"
        lcd.setCursor(0, 1);
        lcd.print("Water Lv:");
        lcd.print(current_water_level, 1);
        lcd.print("% ");
        break;
        
      case 2:
        // Page 3: Light Level and Pump Status
        lcd.setCursor(0, 0);
        lcd.print("Light: ");
        lcd.print(current_light, 1);
        lcd.print("%    ");
        
        // Line 2: Pump status indicators
        lcd.setCursor(0, 1);
        lcd.print("pH:");
        lcd.print(ph_pump_state ? "ON " : "OFF");
        lcd.print(" Wtr:");
        lcd.print(water_pump_state ? "ON " : "OFF");
        break;
    }
  }
}

// --- AUTONOMOUS CONTROL LOGIC ---
void executeControlLogic() {
  if (manual_override) {
    return; // Skip autonomous rules if user has taken manual control
  }
  
  unsigned long now = millis();
  
  // --- pH CONTROL ---
  // Check if mixing/cooldown period has elapsed since last dosing event
  if (now - last_dose_time >= mixing_cooldown_time) {
    
    // If pH is too low or too high, dose pH correction solution
    if ((current_ph < setpoint_ph_min && current_ph > 3.0) || 
        (current_ph > setpoint_ph_max && current_ph < 10.0)) { 
      Serial.print("pH (");
      Serial.print(current_ph);
      Serial.println(") is out of bounds. Dosing pH correction pump.");
      
      // Turn on pH pump
      digitalWrite(PIN_RELAY_PH, HIGH);
      ph_pump_state = true;
      publishTelemetry(); // Publish status update immediately
      
      delay(dose_pulse_duration); // Run pump for short pulse
      
      // Turn off pump
      digitalWrite(PIN_RELAY_PH, LOW);
      ph_pump_state = false;
      last_dose_time = now;
      
      Serial.println("pH dosing pulse completed. Entering mixing cooldown.");
    }
  }
  // Water level control
  if (current_water_level < 25.0 && !water_pump_state) {
    Serial.println("Water level low; activating water pump.");
    digitalWrite(PIN_RELAY_WATER, HIGH);
    water_pump_state = true;
    publishTelemetry();
  } else if (current_water_level > 26.0 && water_pump_state) {
    Serial.println("Water level sufficient; turning off water pump.");
    digitalWrite(PIN_RELAY_WATER, LOW);
    water_pump_state = false;
    publishTelemetry();
  }

} // end of executeControlLogic

// --- TELEMETRY AND ALERTS ---
void publishTelemetry() {
  StaticJsonDocument<256> doc;
  doc["pH"] = current_ph;
  doc["water_level"] = current_water_level;
  doc["light"] = current_light;
  doc["temp"] = current_temp;
  doc["humidity"] = current_humidity;
  doc["ph_pump_active"] = ph_pump_state;
  doc["water_pump_active"] = water_pump_state;
  doc["manual_mode"] = manual_override;

  char buffer[256];
  serializeJson(doc, buffer);

  if (mqttClient.connected()) {
    mqttClient.publish(topic_telemetry, buffer);
    Serial.print("Telemetry sent to MQTT: ");
    Serial.println(buffer);
  } else {
    Serial.println("MQTT not connected, telemetry not sent.");
  }
}

void sendAlert(const char* message) {
  StaticJsonDocument<128> doc;
  doc["alert"] = message;
  doc["pH"] = current_ph;
  doc["water_level"] = current_water_level;
  
  char buffer[128];
  serializeJson(doc, buffer);
  
  Serial.print("ALERT: ");
  Serial.println(buffer);
}

// --- MAIN LOOP ---
void loop() {
  // Re-establish Wi-Fi if lost
  if (WiFi.status() != WL_CONNECTED) {
    setupWifi();
  }
  
  if (!mqttClient.connected()) {
    reconnectMQTT();
  }
  mqttClient.loop();
  
  readSensors();         // Update current sensor readings
  updateLCD();           // Refresh LCD display with live readings
  executeControlLogic(); // Run autonomous rules if not overridden
  
  // Publish telemetry periodically
  unsigned long now = millis();
  if (now - last_telemetry_time >= telemetry_interval) {
    last_telemetry_time = now;
    publishTelemetry();
  }
  
  delay(100); // Short cycle delay
}
