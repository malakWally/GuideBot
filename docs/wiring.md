# Wiring

All sensors share one 5V rail and one GND rail on the breadboard. The battery GND is also joined to this GND rail.

## Power

```
2 × 18650 (7.4V) → 3A fuse → switch → MX1508 +
Battery − → MX1508 − and breadboard GND rail
Arduino Mega powered over USB (laptop or power bank)
```

## Motors (MX1508)

| MX1508 | Connects to |
|---|---|
| IN1 | Mega 5 |
| IN2 | Mega 6 |
| IN3 | Mega 10 |
| IN4 | Mega 11 |
| MOTOR-A | left motors |
| MOTOR-B | right motors |

## Sensors

| Sensor | Pins |
|---|---|
| Ultrasonic front | Trig 30, Echo 31 |
| Ultrasonic left | Trig 32, Echo 33 |
| Ultrasonic right | Trig 34, Echo 35 |
| Ultrasonic head (on handle) | Trig 36, Echo 37 |
| Cliff left (TCRT5000 DO) | 38 |
| Cliff right (TCRT5000 DO) | 39 |
| Water sensor | + → 40 (powered only while reading), S → A1 |
| FSR402 | one leg → 5V, other leg → A0 with 10kΩ to GND |
| LDR module (DO) | A2 |
| ADXL345 | SDA → 20, SCL → 21 |

## Outputs

| Part | Pin |
|---|---|
| Vibration motor (IN) | 7 |
| Buzzer (+) | 8 |
| 3W LED module (S) | 9 |

## Communication

| Part | Pins |
|---|---|
| HC-06 Bluetooth | TXD → 19 (RX1); RXD ← 18 (TX1) through a 1kΩ / 2kΩ divider |
| ESP32-CAM | U0T → 17 (RX2) |
| MicroSD module | MISO 50, MOSI 51, SCK 52, CS 53 |
