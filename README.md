# Arduino Lab Builds

Two small electronics builds from my college labs: a digital clock on an Arduino Uno and a passcode lock on an ESP32.

The photos show the original builds. The original sketches were not kept, so the code here is a newer version, written in December 2026. It compiles and passes its tests on a computer, but it has not been run on the original hardware.

| Digital clock | Passcode lock |
|---|---|
| <img src="photos/digital-clock.jpg" width="420" alt="Arduino Uno, a blue clock module with a coin cell and a 16x2 LCD on a white board, switched off"> | <img src="photos/passcode-lock.jpg" width="300" alt="ESP32, keypad, breadboard with a buzzer and two LEDs, a servo on a cardboard door, and an LCD showing Enter Password"> |

## Digital clock

Shows the time, date and temperature. A DS3231 clock module keeps the time on a coin cell while the Uno is unplugged.

```
 9:30:05 AM  24C
Wed 23 Dec 2026
```

- **Setting it:** open the Serial Monitor at 9600 baud with line ending "Newline" and send `2026-12-23 09:30:00`. Impossible dates such as 30 February are refused.
- **Flat coin cell:** the module remembers that it lost power, so the screen asks for the time instead of showing a wrong one.
- **Temperature:** it comes from the sensor inside the clock module, so it can read slightly above the room.

| Part | Pin | Uno |
|---|---|---|
| Clock module and LCD | SDA | SDA (same as A4) |
| Clock module and LCD | SCL | SCL (same as A5) |
| Clock module and LCD | VCC, GND | 5V, GND |

## Passcode lock

Type the code on the keypad and a servo opens the door for 5 seconds.

| Key | What it does |
|---|---|
| `0`-`9` | Type the code, shown as stars |
| `#` | Enter |
| `*` | Clear, or lock again while it is open |
| `A` | While open: set a new code of 4 to 8 digits, typed twice |

- **Wrong codes:** after three in a row the keypad stops for 30 seconds. Each further wrong code doubles the wait, up to 8 minutes.
- **Unplugging it** does not reset the count, because the count and the code are saved in the ESP32's flash memory.
- **First code:** `1234`. Change it with `A`.

| Part | ESP32 pin |
|---|---|
| Keypad rows 1 to 4 | 13, 14, 27, 26 |
| Keypad columns 1 to 4 | 25, 33, 32, 16 |
| LCD SDA, SCL | 21, 22 |
| Servo signal | 18 |
| Buzzer (active type) | 19 |
| Green LED, red LED | 4, 23, each through 220 Ω |

These pins belong to the new code and may differ from the build in the photo. The servo needs 5 V, with its ground joined to the ESP32's. Many LCD adapters pull SDA and SCL up to 5 V, which is too much for the ESP32, so use a level shifter or an LCD that works at 3.3 V.

It is a lab model and not a real lock: the code is stored unencrypted, and anyone with a USB cable can replace the program.

## Upload

Open the `.ino` file in the Arduino IDE, install the libraries from the Library Manager and upload. If the LCD stays blank, turn the small screw on its adapter, or change `LCD_ADDRESS` to `0x3F`.

| Program | Board | Libraries |
|---|---|---|
| `digital-clock` | Arduino Uno | LiquidCrystal I2C, RTClib |
| `passcode-lock` | ESP32 Dev Module | LiquidCrystal I2C, Keypad, ESP32Servo |

## Tests

The rules of the lock are in [`lock.h`](passcode-lock/lock.h), separate from the pins, so they can be tested without an ESP32. For the clock, the compiled Uno program runs in a [simulator](https://github.com/wokwi/avr8js) with a simulated clock module and LCD. The rest of the lock program, which drives the keypad, servo and screen, is compiled but not tested.

```bash
make test
```

This needs g++, Node.js and arduino-cli with the Uno board and the clock's libraries installed.

## Licence

[MIT](LICENSE)
