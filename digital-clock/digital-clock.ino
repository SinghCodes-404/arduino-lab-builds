// Digital clock: Arduino Uno, DS3231 clock module, 16x2 LCD with I2C adapter.
//
// The DS3231 keeps the time on its coin cell while the Uno is unplugged.
// To set the clock, open the Serial Monitor at 9600 baud and send:
//   2026-12-23 09:30:00

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <RTClib.h>

const uint8_t LCD_ADDRESS = 0x27;  // some adapters use 0x3F
const bool USE_24_HOUR = false;

LiquidCrystal_I2C lcd(LCD_ADDRESS, 16, 2);
RTC_DS3231 rtc;

const char DAYS[7][4] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char MONTHS[12][4] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

char input[24];
uint8_t inputLength = 0;
uint8_t lastSecond = 255;
unsigned long lastRead = 0;

// Each line is padded to the full width, so nothing old is left behind and
// the screen never has to be cleared (clearing makes it flicker).
void showLine(uint8_t row, const char *text) {
  char line[17];
  snprintf(line, sizeof line, "%-16s", text);
  lcd.setCursor(0, row);
  lcd.print(line);
}

void showTime(const DateTime &now) {
  char line[24];
  // The module measures its own temperature, a little above the room's.
  int temperature = (int)lround(rtc.getTemperature());

  if (USE_24_HOUR) {
    snprintf(line, sizeof line, "%02d:%02d:%02d   %3dC",
             now.hour(), now.minute(), now.second(), temperature);
  } else {
    snprintf(line, sizeof line, "%2d:%02d:%02d %s %3dC",
             now.twelveHour(), now.minute(), now.second(),
             now.isPM() ? "PM" : "AM", temperature);
  }
  showLine(0, line);

  snprintf(line, sizeof line, "%s %02d %s %04d", DAYS[now.dayOfTheWeek()],
           now.day(), MONTHS[now.month() - 1], now.year());
  showLine(1, line);
}

// Accepts exactly "YYYY-MM-DD HH:MM:SS" and rejects dates such as 30 February.
bool parseTime(const char *text, DateTime &result) {
  const char *pattern = "dddd-dd-dd dd:dd:dd";
  if (strlen(text) != strlen(pattern)) return false;
  for (uint8_t i = 0; pattern[i]; i++) {
    bool ok = pattern[i] == 'd' ? isDigit(text[i]) : text[i] == pattern[i];
    if (!ok) return false;
  }
  int year = atoi(text);
  if (year < 2000 || year > 2099) return false;
  result = DateTime(year, atoi(text + 5), atoi(text + 8),
                    atoi(text + 11), atoi(text + 14), atoi(text + 17));
  return result.isValid();
}

void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      // One byte past the limit is remembered so long lines are rejected.
      if (inputLength < sizeof input - 1) input[inputLength++] = c;
      continue;
    }
    input[inputLength] = '\0';
    inputLength = 0;
    DateTime wanted;
    if (parseTime(input, wanted)) {
      rtc.adjust(wanted);  // also clears the "lost power" mark
      lastSecond = 255;
      Serial.println(F("Clock set"));
    } else {
      Serial.println(F("Use: YYYY-MM-DD HH:MM:SS"));
    }
  }
}

void setup() {
  Serial.begin(9600);
  lcd.init();
  lcd.backlight();
  while (!rtc.begin()) {
    showLine(0, "Clock module");
    showLine(1, "not found");
    delay(1000);
  }
  Serial.println(F("Ready. Set with: YYYY-MM-DD HH:MM:SS"));
}

void loop() {
  readSerial();
  if (millis() - lastRead < 100) return;
  lastRead = millis();

  // After a flat coin cell the time is wrong, so ask for it instead of
  // showing a wrong one.
  if (rtc.lostPower()) {
    showLine(0, "Time not set");
    showLine(1, "Use serial 9600");
    return;
  }
  DateTime now = rtc.now();
  if (now.second() == lastSecond) return;
  lastSecond = now.second();
  showTime(now);
}
