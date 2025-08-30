#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <espnow.h>

// wifi stuff
const char* ssid = "Optus_53F734";
const char* password = "paceyzymesp2rvq";
const char* DASHBOARD_URL = "http://192.168.0.6:8080";
unsigned long session_start_time = 0;
unsigned long session_focus_time = 0;
unsigned long session_total_time = 0;
int session_distractions = 0;
bool session_active = false;
bool last_focus_state = false;

// phone detection
bool phone_present = false;
unsigned long last_phone_check = 0;
const unsigned long PHONE_CHECK_INTERVAL = 50;
int consecutive_detections = 0;
int consecutive_no_detections = 0;
const int DETECTION_THRESHOLD = 2;

// pins
const int PIN_RED   = 5;
const int PIN_GREEN = 4;
const int PIN_BLUE  = 0;

const int HALL_SENSOR_PIN = 10;

const int TRIG_PIN = 14;
const int ECHO_PIN = 12;

const int BUTTON_PIN = 16;
int prev_button_state = HIGH;
int button_state;
int timer_active = false;
unsigned long button_press_start = 0;

// timer modes
const unsigned long TIMER_MODES[] = {10 * 60 * 1000, 25 * 60 * 1000, 40 * 60 * 1000};
const int MODE_COUNT = 3;
int current_mode = 1;

const int CLK_PIN = 15;
const int DIO_PIN = 13;

unsigned long timer_remaining;
unsigned long last_millis = 0;

const long DISTANCE_THRESHOLD = 50;

// esp-now
uint8_t receiverMAC[] = {0x68, 0xC6, 0x3A, 0xF6, 0x1D, 0xAC};

typedef struct {
  unsigned long timer_remaining;
  bool timer_active;
  int current_mode;
  uint8_t status_light;
  bool device_on;
} timer_data_t;

timer_data_t myData;
unsigned long lastSend = 0;
const unsigned long SEND_INTERVAL = 1000;

void setColor(int red, int green, int blue);
long getDistance();
void updateDisplay();
void tm1637_writeByte(uint8_t data);
void tm1637_start();
void tm1637_stop();
void initESPNOW();
void sendData();
void onDataSent(uint8_t *mac_addr, uint8_t sendStatus);
void connectToWiFi();
void sendSessionData();
void startSession();
void endSession();
void testDashboardConnection();

void setup() {
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BLUE, OUTPUT);
  
  digitalWrite(PIN_RED, HIGH);
  digitalWrite(PIN_GREEN, HIGH);
  digitalWrite(PIN_BLUE, HIGH);
  
  Serial.begin(115200);
  delay(500);
  
  pinMode(CLK_PIN, OUTPUT);
  pinMode(DIO_PIN, OUTPUT);
  digitalWrite(CLK_PIN, HIGH);
  digitalWrite(DIO_PIN, HIGH);
  
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  pinMode(HALL_SENSOR_PIN, INPUT);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  timer_remaining = TIMER_MODES[current_mode];
  
  connectToWiFi();
  
  testDashboardConnection();
  
  initESPNOW();
  
  // ready signal
  setColor(255, 255, 255); 
  delay(500);
  setColor(0, 0, 255);
  
  updateDisplay();
  
  Serial.println("Focus Timer (Sender) Ready!");
  Serial.print("My MAC Address: ");
  Serial.println(WiFi.macAddress());
}

void loop() {
  unsigned long current_millis = millis();
  long distance = getDistance();
  
  // check hall sensor
  if (current_millis - last_phone_check >= PHONE_CHECK_INTERVAL) {
    int hall_value = digitalRead(HALL_SENSOR_PIN);
    
    if (hall_value == HIGH) {
      consecutive_detections++;
      consecutive_no_detections = 0;
      
      if (!phone_present && consecutive_detections >= DETECTION_THRESHOLD) {
        phone_present = true;
        Serial.println("📱 Phone placed (KY-024 magnet detected)!");
      }
    } else {
      consecutive_no_detections++;
      consecutive_detections = 0;
      
      if (phone_present && consecutive_no_detections >= DETECTION_THRESHOLD) {
        phone_present = false;
        Serial.println("📱 Phone removed (KY-024 magnet gone)!");
      }
    }
    
    last_phone_check = current_millis;
    
    // debug output
    static unsigned long last_debug = 0;
    if (current_millis - last_debug > 1000) {
      Serial.print("KY-024: ");
      Serial.print(hall_value);
      Serial.print(" | Magnet: ");
      Serial.println(phone_present ? "DETECTED" : "NOT DETECTED");
      last_debug = current_millis;
    }
  }
  
  bool personPresent = (distance <= DISTANCE_THRESHOLD);
  bool currently_focused = personPresent && phone_present;
  
  if (timer_active) {
    if (currently_focused != last_focus_state) {
      if (!currently_focused) {
        session_distractions++;
        Serial.println("Distraction detected!");
      }
      last_focus_state = currently_focused;
    }
    
    // countdown when focused
    if (currently_focused) {
      unsigned long elapsed = current_millis - last_millis;
      session_focus_time += elapsed;
      
      if (timer_remaining > elapsed) {
        timer_remaining -= elapsed;
      } else {
        timer_remaining = 0;
        endSession();
        timer_active = false;
        Serial.println("Session completed!");
      }
      
      // debug timer every 10 sec
      if (current_millis % 10000 < 200) {
        unsigned long minutes = timer_remaining / 60000;
        unsigned long seconds = (timer_remaining % 60000) / 1000;
        Serial.print("Focus time remaining: ");
        Serial.print(minutes);
        Serial.print(":");
        if (seconds < 10) Serial.print("0");
        Serial.println(seconds);
      }
      
      if (current_millis % 1000 < 200) {
        updateDisplay();
      }
    }
  } else {
    timer_remaining = TIMER_MODES[current_mode];
  }
  
  last_millis = current_millis;
  
  // led colors
  uint8_t status_light = 0;
  if (timer_active) {
    if (personPresent) {
      if (phone_present) {
        status_light = 1;
        setColor(0, 255, 0);
      } else {
        status_light = 2;
        setColor(255, 0, 0);
      }
    } 
    else {
      if (phone_present) {
        status_light = 3;
        setColor(255, 255, 0);
      } else {
        status_light = 0;
        setColor(0, 0, 255);
      }
    }
  } 
  else {
    status_light = 0;
    setColor(0, 0, 255);
  }

  button_state = digitalRead(BUTTON_PIN);
  
  // button press detection
  if (prev_button_state == LOW && button_state == HIGH) {
    button_press_start = current_millis;
  }
  
  if (prev_button_state == HIGH && button_state == LOW) {
    unsigned long press_duration = current_millis - button_press_start;
    
    if (press_duration < 500) {
      // quick tap - start/stop
      if (!timer_active) {
        timer_active = true;
        timer_remaining = TIMER_MODES[current_mode];
        startSession();
        
        int minutes = TIMER_MODES[current_mode] / 60000;
        Serial.print("Focus timer started! ");
        Serial.print(minutes);
        Serial.println(":00 minutes");
      } else {
        timer_active = false;
        endSession();
        Serial.println("Focus timer stopped!");
      }
      
      updateDisplay();
      
    } else {
      // long hold - change mode
      if (!timer_active) {
        current_mode = (current_mode + 1) % MODE_COUNT;
        timer_remaining = TIMER_MODES[current_mode];
        
        int minutes = TIMER_MODES[current_mode] / 60000;
        Serial.print("Mode changed to: ");
        Serial.print(minutes);
        Serial.println(" minutes");
        
        updateDisplay();
      } else {
        Serial.println("Cannot change mode while timer is active");
      }
    }
  }
  
  prev_button_state = button_state;
  
  // send esp-now data
  if (current_millis - lastSend >= SEND_INTERVAL) {
    myData.timer_remaining = timer_remaining;
    myData.timer_active = timer_active;
    myData.current_mode = current_mode;
    myData.status_light = status_light;
    myData.device_on = true;
    
    sendData();
    lastSend = current_millis;
  }
  
  delay(200);
}

void initESPNOW() {
  WiFi.mode(WIFI_STA);
  
  if (esp_now_init() != 0) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }
  
  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  
  esp_now_register_send_cb(onDataSent);
  
  esp_now_add_peer(receiverMAC, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);
}

void sendData() {
  uint8_t result = esp_now_send(receiverMAC, (uint8_t *) &myData, sizeof(myData));
  
  if (result != 0) {
    Serial.println("ESP-NOW send failed");
  }
}

void onDataSent(uint8_t *mac_addr, uint8_t sendStatus) {
}

// invert for common anode
void setColor(int red, int green, int blue) {
  red = 255 - red;
  green = 255 - green;
  blue = 255 - blue;
  
  analogWrite(PIN_RED, red);
  analogWrite(PIN_GREEN, green);
  analogWrite(PIN_BLUE, blue);
}

long getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(5);
  
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  
  if (duration == 0) {
    return 999;
  }
  
  long distance = (duration * 0.0343) / 2;
  
  if (distance > 400) {
    return 400;
  }
  
  return distance;
}

// tm1637 display functions
void tm1637_start() {
  digitalWrite(DIO_PIN, HIGH);
  digitalWrite(CLK_PIN, HIGH);
  delayMicroseconds(2);
  digitalWrite(DIO_PIN, LOW);
  delayMicroseconds(2);
}

void tm1637_stop() {
  digitalWrite(DIO_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(CLK_PIN, HIGH);
  delayMicroseconds(2);
  digitalWrite(DIO_PIN, HIGH);
  delayMicroseconds(2);
}

void tm1637_writeByte(uint8_t data) {
  for (int i = 0; i < 8; i++) {
    digitalWrite(CLK_PIN, LOW);
    delayMicroseconds(3);
    digitalWrite(DIO_PIN, (data & 0x01) ? HIGH : LOW);
    data >>= 1;
    delayMicroseconds(3);
    digitalWrite(CLK_PIN, HIGH);
    delayMicroseconds(3);
  }
  
  // ack
  digitalWrite(CLK_PIN, LOW);
  digitalWrite(DIO_PIN, HIGH);
  delayMicroseconds(3);
  digitalWrite(CLK_PIN, HIGH);
  delayMicroseconds(3);
  digitalWrite(CLK_PIN, LOW);
  delayMicroseconds(3);
}

void updateDisplay() {
  // digit patterns 0-9
  uint8_t digits[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  
  tm1637_start();
  tm1637_writeByte(0x40);
  tm1637_stop();
  
  tm1637_start();
  tm1637_writeByte(0xC0);
  
  if (timer_active) {
    // show countdown
    unsigned long minutes = timer_remaining / 60000;
    unsigned long seconds = (timer_remaining % 60000) / 1000;
    
    tm1637_writeByte(digits[minutes / 10]);
    tm1637_writeByte(digits[minutes % 10] | 0x80);
    tm1637_writeByte(digits[seconds / 10]);
    tm1637_writeByte(digits[seconds % 10]);
  } else {
    // show mode when idle
    int mode_minutes = TIMER_MODES[current_mode] / 60000;
    
    if (mode_minutes < 10) {
      tm1637_writeByte(0x00);
      tm1637_writeByte(digits[1] | 0x80);
      tm1637_writeByte(digits[0]);
      tm1637_writeByte(0x00);
    } else {
      tm1637_writeByte(digits[mode_minutes / 10]);
      tm1637_writeByte(digits[mode_minutes % 10] | 0x80);
      tm1637_writeByte(0x00);
      tm1637_writeByte(0x00);
    }
  }
  
  tm1637_stop();
  
  tm1637_start();
  tm1637_writeByte(0x8C);
  tm1637_stop();
}

void connectToWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("WiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println();
    Serial.println("WiFi connection failed - continuing without dashboard");
  }
}

void startSession() {
  session_start_time = millis();
  session_focus_time = 0;
  session_distractions = 0;
  session_active = true;
  last_focus_state = false;
  
  Serial.println("Session started - tracking focus data");
}

void endSession() {
  if (!session_active) return;
  
  session_active = false;
  session_total_time = millis() - session_start_time;
  
  float focus_percentage = 0.0;
  if (session_total_time > 0) {
    focus_percentage = (float)session_focus_time / (float)session_total_time * 100.0;
  }
  
  // session summary
  Serial.println("=== SESSION SUMMARY ===");
  Serial.print("Total time: ");
  Serial.print(session_total_time / 1000);
  Serial.println(" seconds");
  Serial.print("Focus time: ");
  Serial.print(session_focus_time / 1000);
  Serial.println(" seconds");
  Serial.print("Focus percentage: ");
  Serial.print(focus_percentage);
  Serial.println("%");
  Serial.print("Distractions: ");
  Serial.println(session_distractions);
  
  sendSessionData();
}

void sendSessionData() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected - cannot send session data");
    return;
  }
  
  Serial.print("WiFi connected! IP: ");
  Serial.println(WiFi.localIP());
  
  WiFiClient client;
  HTTPClient http;
  
  String url = String(DASHBOARD_URL) + "/api/sessions";
  Serial.print("Connecting to: ");
  Serial.println(url);
  
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");
  
  float focus_percentage = 0.0;
  if (session_total_time > 0) {
    focus_percentage = (float)session_focus_time / (float)session_total_time * 100.0;
  }
  
  bool completed = (timer_remaining == 0);
  
  // json payload
  String jsonData = "{";
  jsonData += "\"device_id\":\"edufocus_001\",";
  jsonData += "\"duration_seconds\":" + String(session_total_time / 1000) + ",";
  jsonData += "\"focus_percentage\":" + String(focus_percentage) + ",";
  jsonData += "\"distraction_count\":" + String(session_distractions) + ",";
  jsonData += "\"completed\":" + String(completed ? "true" : "false");
  jsonData += "}";
  
  Serial.println("Sending session data to dashboard:");
  Serial.println(jsonData);
  
  int httpResponseCode = http.POST(jsonData);
  
  Serial.print("HTTP Response Code: ");
  Serial.println(httpResponseCode);
  
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.print("Dashboard response: ");
    Serial.println(response);
  } else {
    Serial.print("Error sending to dashboard. Code: ");
    Serial.println(httpResponseCode);
    
    // error codes
    if (httpResponseCode == -1) {
      Serial.println("Connection failed");
    } else if (httpResponseCode == -11) {
      Serial.println("Timeout");
    } else if (httpResponseCode == -3) {
      Serial.println("Connection lost");
    }
  }
  
  http.end();
}

void testDashboardConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected - skipping dashboard test");
    return;
  }
  
  Serial.println("Testing dashboard connection...");
  
  WiFiClient client;
  HTTPClient http;
  
  String url = String(DASHBOARD_URL) + "/api/stats/today";
  Serial.print("Testing URL: ");
  Serial.println(url);
  
  http.begin(client, url);
  http.setTimeout(5000);
  
  int httpResponseCode = http.GET();
  
  Serial.print("Test response code: ");
  Serial.println(httpResponseCode);
  
  if (httpResponseCode > 0) {
    Serial.println("✓ Dashboard connection successful!");
  } else {
    Serial.println("✗ Dashboard connection failed!");
    Serial.println("Make sure the dashboard is running on:");
    Serial.println("cd ~/src/edufocus-dashboard && python3 app.py");
  }
  
  http.end();
}
