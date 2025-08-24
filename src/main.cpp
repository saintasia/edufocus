#include <Arduino.h>

// input/output pins
// rgb channels
const int PIN_RED   = 5;   // D1
const int PIN_GREEN = 4;   // D2
const int PIN_BLUE  = 0;   // D3

// light sensor
const int PHOTO_SENSOR = A0;    

// ultrasonic sensor
const int TRIG_PIN = 14;  // D5      
const int ECHO_PIN = 12;  // D6

// button
const int BUTTON_PIN = 16;  // D0
int prev_button_state = HIGH; // initial state is HIGH (not pressed)
int button_state;
int timer_active = false;
unsigned long button_press_start = 0;

// timer modes and current mode
const unsigned long TIMER_MODES[] = {10 * 60 * 1000, 25 * 60 * 1000, 40 * 60 * 1000}; // 10, 25, 40 minutes
const int MODE_COUNT = 3;
int current_mode = 1; // Start with 25min mode (index 1)

// 4-digit display pins
const int CLK_PIN = 15;  // D8
const int DIO_PIN = 13;  // D7

// timer variables
unsigned long timer_remaining;
unsigned long last_millis = 0;

// thresholds           
const long DISTANCE_THRESHOLD = 50;

void setColor(int red, int green, int blue);

long getDistance();

void updateDisplay();
void tm1637_writeByte(uint8_t data);
void tm1637_start();
void tm1637_stop();

void setup() {
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BLUE, OUTPUT);
  
  // turn off LEDs
  digitalWrite(PIN_RED, HIGH);
  digitalWrite(PIN_GREEN, HIGH);
  digitalWrite(PIN_BLUE, HIGH);
  
  Serial.begin(115200);
  delay(500);
  
  // setup display pins
  pinMode(CLK_PIN, OUTPUT);
  pinMode(DIO_PIN, OUTPUT);
  digitalWrite(CLK_PIN, HIGH);
  digitalWrite(DIO_PIN, HIGH);
  
  // ultrasonic pins
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  // button pin
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  // initialize timer with current mode
  timer_remaining = TIMER_MODES[current_mode];
  
  // system ready white flash
  setColor(255, 255, 255); 
  delay(500);
  setColor(0, 0, 255); // blue for idle
  
  // initialize display with timer
  updateDisplay();
}

void loop() {
  unsigned long current_millis = millis();
  long distance = getDistance();
  
  int photoValue = analogRead(PHOTO_SENSOR);

  // get light state
  String lightState;
  if (photoValue < 1000) {
    lightState = "dark";
  } else {
    lightState = "bright";
  }
  
  // detect person
  bool personPresent = (distance <= DISTANCE_THRESHOLD);
  if (timer_active) {
    // count down when focused
    if (personPresent && lightState == "dark") {
      unsigned long elapsed = current_millis - last_millis;
      
      // decrease remaining time
      if (timer_remaining > elapsed) {
        timer_remaining -= elapsed;
      } else {
        timer_remaining = 0;
      }
      
      // print remaining time every 5 seconds
      if (current_millis % 5000 < 200) {
        unsigned long minutes = timer_remaining / 60000;
        unsigned long seconds = (timer_remaining % 60000) / 1000;
        Serial.print("Focus time remaining: ");
        Serial.print(minutes);
        Serial.print(":");
        if (seconds < 10) Serial.print("0");
        Serial.println(seconds);
      }
      
      // update display every second
      if (current_millis % 1000 < 200) {
        updateDisplay();
      }
    }
  } else {
    // reset timer when inactive
    timer_remaining = TIMER_MODES[current_mode];
  }
  
  // update millis
  last_millis = current_millis;
  
  // color changing logic
  if (timer_active) {
    // switch color based on presence and lighting
    if (personPresent) {
      if (lightState == "dark") {
        setColor(0, 255, 0); // green
      } else {
        setColor(255, 0, 0); // red
      }
    } 
    else {
      if (lightState == "dark") {
        setColor(255, 255, 0); // yellow
      } else {
        setColor(0, 0, 255); // blue
      }
    }
  } 
  else {
    setColor(0, 0, 255); // blue for idle
  }

  button_state = digitalRead(BUTTON_PIN);
  
  // Detect button press start (LOW to HIGH = button pressed)
  if (prev_button_state == LOW && button_state == HIGH) {
    button_press_start = current_millis;
  }
  
  // Detect button release (HIGH to LOW = button released)
  if (prev_button_state == HIGH && button_state == LOW) {
    unsigned long press_duration = current_millis - button_press_start;
    
    if (press_duration < 500) {
      // Quick tap (under 500ms) - start/stop timer
      timer_active = !timer_active;
      
      if (timer_active) {
        timer_remaining = TIMER_MODES[current_mode];
        int minutes = TIMER_MODES[current_mode] / 60000;
        Serial.print("Focus timer started! ");
        Serial.print(minutes);
        Serial.println(":00 minutes");
      } else {
        Serial.println("Focus timer stopped!");
      }
      
      updateDisplay();
      
    } else {
      // Medium/Long hold (500ms+) - change mode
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
  
  // save the current state as previous for next loop
  prev_button_state = button_state;
  
  delay(200);
}

// inverts the values for anode LED
void setColor(int red, int green, int blue) {
  red = 255 - red;
  green = 255 - green;
  blue = 255 - blue;
  
  analogWrite(PIN_RED, red);
  analogWrite(PIN_GREEN, green);
  analogWrite(PIN_BLUE, blue);
}

// mesaures distance from sonar
long getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(5);
  
  // send pulse
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  // get echo time
  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  
  if (duration == 0) {
    return 999;
  }
  
  // get distance in cm
  long distance = (duration * 0.0343) / 2;
  
  if (distance > 400) {
    return 400; // max distance
  }
  
  return distance;
}

// Minimal TM1637 implementation - power efficient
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
  
  // Wait for ACK
  digitalWrite(CLK_PIN, LOW);
  digitalWrite(DIO_PIN, HIGH);
  delayMicroseconds(3);
  digitalWrite(CLK_PIN, HIGH);
  delayMicroseconds(3);
  digitalWrite(CLK_PIN, LOW);
  delayMicroseconds(3);
}

void updateDisplay() {
  // Simple digit patterns (0-9)
  uint8_t digits[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  
  // Command 1: Set data
  tm1637_start();
  tm1637_writeByte(0x40);
  tm1637_stop();
  
  // Command 2: Set address and data
  tm1637_start();
  tm1637_writeByte(0xC0);
  
  if (timer_active) {
    // Show timer countdown
    unsigned long minutes = timer_remaining / 60000;
    unsigned long seconds = (timer_remaining % 60000) / 1000;
    
    tm1637_writeByte(digits[minutes / 10]);
    tm1637_writeByte(digits[minutes % 10] | 0x80); // With colon
    tm1637_writeByte(digits[seconds / 10]);
    tm1637_writeByte(digits[seconds % 10]);
  } else {
    // Show current mode when stopped (10, 25, or 40)
    int mode_minutes = TIMER_MODES[current_mode] / 60000;
    
    if (mode_minutes < 10) {
      // For single digit (like 10), show " 10 " (space, 1, 0, space)
      tm1637_writeByte(0x00); // blank
      tm1637_writeByte(digits[1] | 0x80); // 1 with colon
      tm1637_writeByte(digits[0]); // 0
      tm1637_writeByte(0x00); // blank
    } else {
      // For two digits (25, 40), show "25  " or "40  "
      tm1637_writeByte(digits[mode_minutes / 10]);
      tm1637_writeByte(digits[mode_minutes % 10] | 0x80); // With colon
      tm1637_writeByte(0x00); // blank
      tm1637_writeByte(0x00); // blank
    }
  }
  
  tm1637_stop();
  
  // Command 3: Display control (turn on with medium brightness)
  tm1637_start();
  tm1637_writeByte(0x8C); // Display ON + medium brightness
  tm1637_stop();
}
