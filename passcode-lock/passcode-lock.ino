// Passcode lock: ESP32, 4x4 keypad, 16x2 LCD with I2C adapter, servo,
// buzzer, green and red LED. The rules are in lock.h; this file does the wiring.
//
// Keys:  0-9 type   # enter   * clear, or lock again while open
//        A (while open) set a new code

#include <ESP32Servo.h>
#include <Keypad.h>
#include <LiquidCrystal_I2C.h>
#include <Preferences.h>
#include <Wire.h>
#include "lock.h"

const char FIRST_CODE[] = "1234";  // only until a new one is set with A
const uint8_t LCD_ADDRESS = 0x27;  // some adapters use 0x3F
const int CLOSED_ANGLE = 0, OPEN_ANGLE = 90;

const uint8_t SDA_PIN = 21, SCL_PIN = 22;
const uint8_t SERVO_PIN = 18, BUZZER_PIN = 19, GREEN_PIN = 4, RED_PIN = 23;
byte rowPins[4] = {13, 14, 27, 26};
byte colPins[4] = {25, 33, 32, 16};
char keys[4][4] = {{'1', '2', '3', 'A'},
                   {'4', '5', '6', 'B'},
                   {'7', '8', '9', 'C'},
                   {'*', '0', '#', 'D'}};

Keypad keypad(makeKeymap(keys), rowPins, colPins, 4, 4);
LiquidCrystal_I2C lcd(LCD_ADDRESS, 16, 2);
Servo servo;
Preferences flash;  // keeps the code and the wrong tries without power
Lock lock;

char shown[2][17];
const char *message = nullptr;
uint32_t messageUntil = 0, buzzerUntil = 0;

// Writes a line only when it changes.
void showLine(uint8_t row, const char *text) {
  char line[17];
  snprintf(line, sizeof line, "%-16s", text);
  if (strcmp(line, shown[row]) == 0) return;
  strcpy(shown[row], line);
  lcd.setCursor(0, row);
  lcd.print(line);
}

void buzz(uint32_t ms) {
  digitalWrite(BUZZER_PIN, HIGH);
  buzzerUntil = millis() + ms;
}

void say(const char *text) {
  message = text;
  messageUntil = millis() + 1500;
}

void draw() {
  char second[24] = "";
  const char *first = "";
  switch (lock.state()) {
    case Lock::LOCKED:      first = "Enter Password"; break;
    case Lock::UNLOCKED:        first = "Open"; strcpy(second, "* lock  A change"); break;
    case Lock::NEW_CODE:    first = "New code (4-8)"; break;
    case Lock::REPEAT_CODE: first = "Repeat new code"; break;
    case Lock::BLOCKED:
      first = "Too many tries";
      snprintf(second, sizeof second, "Wait %lu s",
               (unsigned long)lock.blockSecondsLeft(millis()));
      break;
  }
  if (lock.typedLength() > 0) {
    memset(second, '*', lock.typedLength());
    second[lock.typedLength()] = '\0';
  } else if (message) {
    strncpy(second, message, 16);
    second[16] = '\0';
  }
  showLine(0, first);
  showLine(1, second);
}

void react(Lock::Event event) {
  switch (event) {
    case Lock::NONE: return;
    case Lock::KEY: message = nullptr; buzz(30); break;
    case Lock::OPENED:
      flash.putUChar("failures", 0);
      message = nullptr;
      buzz(200);
      break;
    case Lock::RELOCKED: message = nullptr; buzz(60); break;
    case Lock::WRONG:
      flash.putUChar("failures", lock.failures());
      if (lock.state() != Lock::BLOCKED) say("Wrong code");
      buzz(800);
      break;
    case Lock::CODE_CHANGED:
      flash.putString("code", lock.code());
      say("Code changed");
      buzz(200);
      break;
    case Lock::CODE_REJECTED: say("Try again"); buzz(800); break;
  }
}

void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  Wire.begin(SDA_PIN, SCL_PIN);
  lcd.init();
  lcd.backlight();
  servo.setPeriodHertz(50);
  servo.attach(SERVO_PIN, 500, 2400);
  servo.write(CLOSED_ANGLE);

  flash.begin("lock", false);
  String code = flash.getString("code", FIRST_CODE);
  lock.begin(code.c_str(), flash.getUChar("failures", 0), millis());
}

void loop() {
  uint32_t now = millis();
  char k = keypad.getKey();
  react(k ? lock.key(k, now) : lock.tick(now));

  if (message && (int32_t)(now - messageUntil) >= 0) message = nullptr;
  if ((int32_t)(now - buzzerUntil) >= 0) digitalWrite(BUZZER_PIN, LOW);

  digitalWrite(GREEN_PIN, lock.unlocked());
  digitalWrite(RED_PIN, !lock.unlocked());
  static bool wasUnlocked = false;
  if (lock.unlocked() != wasUnlocked) {
    wasUnlocked = lock.unlocked();
    servo.write(wasUnlocked ? OPEN_ANGLE : CLOSED_ANGLE);
  }
  draw();
}
